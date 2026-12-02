// SPDX-License-Identifier: MIT
/* Hardware ABI/bring-up probe. Requires DRM master and an active CRTC.
 * Build: cc -Wall -Wextra -O2 sm7125-crtc-luts.c $(pkg-config --cflags --libs libdrm) -o sm7125-crtc-luts
 * Default: TEST_ONLY requests, no pixel changes. --swap: visible live swaps.
 */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#define EDGE 17
#define NODES (EDGE * EDGE * EDGE)

static volatile sig_atomic_t stop;
static void interrupted(int sig) { (void)sig; stop = 1; }

static uint32_t property(int fd, uint32_t obj, uint32_t type,
                         const char *name, uint64_t *value)
{
    drmModeObjectProperties *props = drmModeObjectGetProperties(fd, obj, type);
    uint32_t id = 0;
    if (!props) return 0;
    for (uint32_t i = 0; i < props->count_props; i++) {
        drmModePropertyRes *p = drmModeGetProperty(fd, props->props[i]);
        if (p && !strcmp(p->name, name)) {
            id = p->prop_id;
            if (value) *value = props->prop_values[i];
        }
        drmModeFreeProperty(p);
    }
    drmModeFreeObjectProperties(props);
    return id;
}

static int commit(int fd, uint32_t crtc, uint32_t degamma_prop, uint32_t gamut_prop,
                  uint32_t igc, uint32_t gamut, int test)
{
    drmModeAtomicReq *req = drmModeAtomicAlloc();
    int ret;
    if (!req) return -1;
    if (drmModeAtomicAddProperty(req, crtc, degamma_prop, igc) < 0 ||
        drmModeAtomicAddProperty(req, crtc, gamut_prop, gamut) < 0) {
        drmModeAtomicFree(req);
        return -1;
    }
    ret = drmModeAtomicCommit(fd, req, DRM_MODE_ATOMIC_ALLOW_MODESET |
                             (test ? DRM_MODE_ATOMIC_TEST_ONLY : 0), NULL);
    drmModeAtomicFree(req);
    return ret;
}

int main(int argc, char **argv)
{
    int fd, result = 1, swap = argc == 3 && !strcmp(argv[2], "--swap");
    uint32_t crtc = 0, dp, gp, blobs[3] = {0}, saved[2] = {0};
    uint64_t old_d = 0, old_g = 0, lut_size = 0;
    struct drm_color_lut igc[256] = {0}, identity[NODES] = {0}, asymmetric[NODES] = {0};
    drmModeRes *resources;
    if (argc < 2 || argc > 3 || (argc == 3 && !swap)) {
        fprintf(stderr, "usage: %s /dev/dri/cardN [--swap]\n", argv[0]);
        return 2;
    }
    fd = open(argv[1], O_RDWR | O_CLOEXEC);
    if (fd < 0) { perror("open"); return 1; }
    if (drmSetClientCap(fd, DRM_CLIENT_CAP_ATOMIC, 1) || drmSetMaster(fd)) {
        perror("atomic cap / DRM master (stop compositor first)");
        goto close_fd;
    }
    resources = drmModeGetResources(fd);
    if (!resources) { perror("resources"); goto close_fd; }
    for (int i = 0; i < resources->count_crtcs; i++) {
        drmModeCrtc *c = drmModeGetCrtc(fd, resources->crtcs[i]);
        if (c && c->mode_valid && property(fd, c->crtc_id, DRM_MODE_OBJECT_CRTC,
                                          "DPU_3D_LUT", NULL))
            crtc = c->crtc_id;
        drmModeFreeCrtc(c);
        if (crtc) break;
    }
    drmModeFreeResources(resources);
    if (!crtc) { fprintf(stderr, "no active CRTC with DPU_3D_LUT\n"); goto close_fd; }
    dp = property(fd, crtc, DRM_MODE_OBJECT_CRTC, "DEGAMMA_LUT", &old_d);
    gp = property(fd, crtc, DRM_MODE_OBJECT_CRTC, "DPU_3D_LUT", &old_g);
    property(fd, crtc, DRM_MODE_OBJECT_CRTC, "DEGAMMA_LUT_SIZE", &lut_size);
    if (!dp || !gp || lut_size != 256) {
        fprintf(stderr, "wrong/missing CRTC properties, degamma size=%llu\n",
                (unsigned long long)lut_size);
        goto close_fd;
    }
    /* Keep private copies: replacing the CRTC state may destroy old blob IDs. */
    const uint64_t old_ids[] = {old_d, old_g};
    for (unsigned i = 0; i < 2; i++) {
        if (!old_ids[i]) continue;
        drmModePropertyBlobRes *blob = drmModeGetPropertyBlob(fd, old_ids[i]);
        if (!blob) { perror("save old blob"); goto cleanup; }
        int ret = drmModeCreatePropertyBlob(fd, blob->data, blob->length, &saved[i]);
        drmModeFreePropertyBlob(blob);
        if (ret) { perror("copy old blob"); goto cleanup; }
    }
    for (unsigned i = 0; i < 256; i++)
        igc[i].red = igc[i].green = igc[i].blue = (i * 65535u + 127) / 255;
    /* External ABI: R varies fastest, then G, then B. */
    for (unsigned b = 0; b < EDGE; b++)
        for (unsigned g = 0; g < EDGE; g++)
            for (unsigned r = 0; r < EDGE; r++) {
                unsigned n = r + EDGE * (g + EDGE * b);
                identity[n].red = (r * 65535u + 8) / 16;
                identity[n].green = (g * 65535u + 8) / 16;
                identity[n].blue = (b * 65535u + 8) / 16;
                /* Deliberately unequal channels and cross-channel dependence. */
                asymmetric[n].red = (3u * identity[n].green + identity[n].blue) / 4;
                asymmetric[n].green = identity[n].blue / 2;
                asymmetric[n].blue = (identity[n].red + 65535u) / 2;
            }
    if (drmModeCreatePropertyBlob(fd, igc, sizeof(igc), &blobs[0]) ||
        drmModeCreatePropertyBlob(fd, identity, sizeof(identity), &blobs[1]) ||
        drmModeCreatePropertyBlob(fd, asymmetric, sizeof(asymmetric), &blobs[2])) {
        perror("create blob"); goto cleanup;
    }
    if (commit(fd, crtc, dp, gp, blobs[0], blobs[1], 1) ||
        commit(fd, crtc, dp, gp, blobs[0], blobs[2], 1) ||
        commit(fd, crtc, dp, gp, 0, 0, 1)) {
        perror("valid LUT / bypass TEST_ONLY"); goto cleanup;
    }
    /* Reject 4912/4914/4916 nodes and a non-integral drm_color_lut. */
    const size_t bad_gamut[] = {(NODES-1)*8, (NODES+1)*8, 4916*8, NODES*8+1};
    const size_t bad_igc[] = {255*8, 257*8, 256*8+1};
    void *bad = calloc(1, 4916 * 8);
    if (!bad) goto cleanup;
    for (unsigned which = 0; which < 2; which++) {
        const size_t *sizes = which ? bad_igc : bad_gamut;
        size_t count = which ? sizeof(bad_igc)/sizeof(*sizes) : sizeof(bad_gamut)/sizeof(*sizes);
        for (size_t i = 0; i < count; i++) {
            uint32_t id;
            if (drmModeCreatePropertyBlob(fd, bad, sizes[i], &id)) {
                perror("malformed blob creation"); free(bad); goto cleanup;
            }
            errno = 0;
            int ret = commit(fd, crtc, dp, gp, which ? id : blobs[0],
                             which ? blobs[1] : id, 1);
            int err = errno;
            drmModeDestroyPropertyBlob(fd, id);
            if (!ret || err != EINVAL) {
                fprintf(stderr, "wrong malformed-blob result: which=%u bytes=%zu ret=%d errno=%d\n",
                        which, sizes[i], ret, err);
                free(bad); goto cleanup;
            }
        }
    }
    free(bad);
    puts("PASS: valid/bypass TEST_ONLY; exact 256 / 4913 ABI; malformed sizes rejected");
    /* This cap must not activate gamescope's per-plane path. */
    errno = 0;
    if (!drmSetClientCap(fd, DRM_CLIENT_CAP_PLANE_COLOR_PIPELINE, 1)) {
        fprintf(stderr, "unexpected plane color pipeline support\n"); goto cleanup;
    }
    if (errno != EOPNOTSUPP && errno != EINVAL) {
        perror("unexpected plane cap error"); goto cleanup;
    }
    puts("PASS: per-plane pipeline cap unavailable");
    result = 0;
    if (swap) {
        signal(SIGINT, interrupted);
        signal(SIGTERM, interrupted);
        puts("Swapping identity/asymmetric every second; inspect/capture scanout. Ctrl-C restores.");
        for (unsigned i = 0; !stop; i++) {
            unsigned index = 1 + (i & 1);
            if (commit(fd, crtc, dp, gp, blobs[0], blobs[index], 0)) {
                perror("live swap"); result = 1; break;
            }
            printf("%s\n", index == 1 ? "identity" : "asymmetric");
            fflush(stdout);
            sleep(1);
        }
        if (commit(fd, crtc, dp, gp, saved[0], saved[1], 0)) {
            perror("restore"); result = 1;
        }
    }
cleanup:
    for (unsigned i = 0; i < 3; i++)
        if (blobs[i]) drmModeDestroyPropertyBlob(fd, blobs[i]);
    for (unsigned i = 0; i < 2; i++)
        if (saved[i]) drmModeDestroyPropertyBlob(fd, saved[i]);
close_fd:
    close(fd); /* Patched master_drop must leave all output color blocks bypassed. */
    return result;
}
