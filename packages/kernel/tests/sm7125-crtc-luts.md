# SM7125 CRTC LUT bring-up

This version uses downstream's AHB/MMIO fallback for DSPP IGC v3.1 and gamut
v4.2. REGDMA v1.2 is not implemented; there is deliberately no `lutdma` DT
resource. The DT resource for a future DMA backend is 0x0aeac000/0x214.
No plane colorops are created on SM7125. SC7180 and SM8550+ keep their existing
catalogs and behavior (the new master-drop cleanup only runs on SM7125).

## ABI

- CRTC `DEGAMMA_LUT`: exactly 256 `struct drm_color_lut` entries (2048 bytes).
- CRTC `DEGAMMA_LUT_SIZE`: 256.
- CRTC `DPU_3D_LUT`: exactly 4913 `struct drm_color_lut` entries (39304 bytes).
- 3D node index: `r + 17 * (g + 17 * b)`, r/g/b in 0..16 (red fastest).
- Each entry is u16 red, green, blue, reserved; channel values span 0..65535.
- Blob id 0 bypasses the relevant block. No padded 4916-entry userspace ABI.
- Quantization and four 1229-slot hardware tables are driver internals.

The 3D property already uses exact expected-size validation from 0068. This
kernel's drm_property_replace_blob_from_id implementation takes max_size,
expected_size, expected_elem_size in that order; its header parameter names
are misleading. The Atoll change additionally checks exact degamma byte size.

## Status / limits

Compiled: dpu_hw_catalog.o, dpu_hw_dspp.o, dpu_crtc.o, dpu_kms.o, msm_drv.o;
Huaxing and Tianma Joyeuse DTBs; host test program with -Wall -Wextra -Werror.
No image build, installation or hardware test has been performed.

The initial old-gamut adapter stripes nodes across four tables and uses
G/B/R packed components with 12-bit values. Downstream proves the register
ports, table dimensions and upload protocol, but does not document the
red-fastest/component conversion. These conversion choices remain hypotheses
until identity + asymmetric hardware tests pass. Do not treat compilation or
TEST_ONLY success as proof of correct colors.

DSPP mode 17's downstream AHB path has no demonstrated inactive-bank swap.
A running video-mode panel can read LUT RAM during MMIO writes. The first
bring-up exposes atomic KMS state/properties, but does not promise atomic LUT
RAM visibility, seamless live swaps or tear-free updates. REGDMA/timing work
is required if the live-swap test fails. No hidden forced modesets or changes
to userspace's ALLOW_MODESET permission are introduced.

Disable writes bypass for IGC/gamut/PCC/GC and flushes the old DSPP before
power release. Saved atomic blobs survive a normal disable so suspend/resume
can restore them. DRM master drop (including display-owner fd close/crash)
clears all four output color blobs through a blocking atomic transaction;
render-client close does not clear them. Test both direct DROP_MASTER and
process crash. Handoff allocation/commit failures are logged; error recovery still needs
device testing.

## Device validation

Build the probe on the device (or cross-compile against ARM64 libdrm):

```sh
cc -O2 -Wall -Wextra -Werror sm7125-crtc-luts.c \
  $(pkg-config --cflags --libs libdrm) -o sm7125-crtc-luts
```

The probe needs DRM master and an already active CRTC. Run it from SSH/VT after
relinquishing the compositor's DRM master; it does not allocate a framebuffer
or modeset a stopped display. Select the KMS card, not the render node.

1. Run `./sm7125-crtc-luts /dev/dri/cardN`. It submits TEST_ONLY requests for
   identity, asymmetric and bypass transforms, accepts 256/4913 entries and
   rejects 255/257 degamma, 4912/4914/4916 gamut and non-integral entries.
   The plane color-pipeline cap must remain unavailable.
2. Show RGB ramps, a neutral ramp and a spatial RGB grid in the framebuffer.
   Run `./sm7125-crtc-luts /dev/dri/cardN --swap`. Identity must match bypass;
   asymmetric must implement R'=(3G+B)/4, G'=B/2, B'=(R+1)/2. This catches
   axis/component swaps; compare a capture/CRC against a software reference.
3. Record scanout while swapping. Look for partial-frame LUT changes and
   underflows; TEST_ONLY and screenshots alone cannot prove absence of tearing.
   Repeat with gamescope 0017 and confirm bPlaneLuts=false and output LUT usage.
4. Stop the probe normally and via SIGKILL; return DRM master to KWin. Inspect
   output for inherited tint and read CRTC properties: all output color blobs
   should be 0. Repeat for gamescope exit/crash and explicit DROP_MASTER.
5. With a non-identity transform active, suspend/resume, then disable/re-enable
   the CRTC. After resume the transform should be restored; after handoff the
   output should be bypassed. Check dmesg for DPU/SMMU/underflow errors.

Record kernel commit, panel variant, properties/cap output, scanout captures,
commit latencies and logs. These five hardware checks remain pending.
