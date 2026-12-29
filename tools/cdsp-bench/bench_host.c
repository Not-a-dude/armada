#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "bench_common.h"

#define BUFFER_BYTES (64 * 1024)
#define ROUNDS 128
#define SAMPLES 7

#define RPC_SCALARS_MAKEX(attr, method, in, out, oin, oout) \
	((((uint32_t)(attr) & 0x7u) << 29) | \
	 (((uint32_t)(method) & 0x1fu) << 24) | \
	 (((uint32_t)(in) & 0xffu) << 16) | \
	 (((uint32_t)(out) & 0xffu) << 8) | \
	 (((uint32_t)(oin) & 0x0fu) << 4) | \
	 ((uint32_t)(oout) & 0x0fu))
#define RPC_SCALARS_MAKE(method, in, out) \
	RPC_SCALARS_MAKEX(0, method, in, out, 0, 0)

/* Kernel FastRPC UAPI structures and ioctls (include/uapi/misc/fastrpc.h). */
struct fastrpc_invoke_args {
	uint64_t ptr;
	uint64_t length;
	int32_t fd;
	uint32_t attr;
};

struct fastrpc_invoke {
	uint32_t handle;
	uint32_t sc;
	uint64_t args;
};

struct fastrpc_alloc_dma_buf {
	int32_t fd;
	uint32_t flags;
	uint64_t size;
};

struct fastrpc_mem_map {
	int32_t version;
	int32_t fd;
	int32_t offset;
	uint32_t flags;
	uint64_t vaddrin;
	uint64_t length;
	uint64_t vaddrout;
	int32_t attrs;
	int32_t reserved[4];
};

struct fastrpc_mem_unmap {
	int32_t version;
	int32_t fd;
	uint64_t vaddr;
	uint64_t length;
	int32_t reserved[5];
};

struct fastrpc_ioctl_set_option {
	uint32_t req;
	uint32_t value;
	int32_t reserved[6];
};

#define FASTRPC_IOCTL_ALLOC_DMA_BUFF _IOWR('R', 1, struct fastrpc_alloc_dma_buf)
#define FASTRPC_IOCTL_INVOKE         _IOWR('R', 3, struct fastrpc_invoke)
#define FASTRPC_IOCTL_MEM_MAP        _IOWR('R', 10, struct fastrpc_mem_map)
#define FASTRPC_IOCTL_MEM_UNMAP      _IOWR('R', 11, struct fastrpc_mem_unmap)
#define FASTRPC_IOCTL_SET_OPTION     _IOWR('R', 12, struct fastrpc_ioctl_set_option)

#define FASTRPC_POLL_MODE 1
#define FASTRPC_MAP_STATIC 0

/* libhexagonrpc ABI for opening modules inside an active hexagonrpcd session. */
struct hexagonrpc_method {
	uint32_t msg_id;
	uint8_t in_nums;
	uint8_t in_bufs;
	uint8_t out_nums;
	uint8_t out_bufs;
};

typedef int (*fastrpc2_fn)(const struct hexagonrpc_method *, int, uint32_t, ...);

/* Qualcomm userspace libcdsprpc.so dynamic ABI subset (quic/fastrpc v1.0.10). */
typedef uint64_t remote_handle64;

struct cdsprpc_buf {
	void *pv;
	size_t len;
};

union cdsprpc_arg {
	struct cdsprpc_buf buf;
	uint32_t h32;
	remote_handle64 h64;
};

struct remote_rpc_control_unsigned_module {
	int domain;
	int enable;
};

struct remote_rpc_control_latency {
	uint32_t enable;
	uint32_t latency;
};

#define CDSP_DOMAIN_ID 3
#define DSPRPC_CONTROL_LATENCY 1
#define DSPRPC_CONTROL_UNSIGNED_MODULE 2
#define RPC_DISABLE_QOS 0
#define RPC_POLL_QOS 3
#define RPCMEM_HEAP_ID_SYSTEM 25
#define RPCMEM_DEFAULT_FLAGS 1

typedef int (*remote_session_control_fn)(uint32_t req, void *data, uint32_t len);
typedef int (*remote_handle64_open_fn)(const char *name, remote_handle64 *ph);
typedef int (*remote_handle64_invoke_fn)(remote_handle64 h, uint32_t sc,
					 union cdsprpc_arg *pra);
typedef int (*remote_handle64_close_fn)(remote_handle64 h);
typedef int (*remote_handle64_control_fn)(remote_handle64 h, uint32_t req,
					  void *data, uint32_t len);
typedef void *(*rpcmem_alloc_fn)(int heapid, uint32_t flags, int size);
typedef void (*rpcmem_free_fn)(void *po);

enum transport_mode {
	MODE_AUTO = 0,
	MODE_LIBCDSPRPC,
	MODE_HEXAGONRPC,
	MODE_DIRECT,
};

struct dma_buffer {
	void *ptr;
	size_t size;
	int fd;
	uint64_t raddr;
	bool mapped_dsp;
	bool from_rpcmem;
};

struct bench_session {
	enum transport_mode mode;
	int fd;
	uint32_t handle32;
	uint32_t proc_handle32;
	bool has_proc_handle;
	bool poll_enabled;

	void *dl_handle;
	remote_session_control_fn session_control;
	remote_handle64_open_fn h64_open;
	remote_handle64_invoke_fn h64_invoke;
	remote_handle64_close_fn h64_close;
	remote_handle64_control_fn h64_control;
	rpcmem_alloc_fn rpcmem_alloc;
	rpcmem_free_fn rpcmem_free;
	remote_handle64 handle64;

	struct dma_buffer buf_req;
	struct dma_buffer buf_a;
	struct dma_buffer buf_b;
	struct dma_buffer buf_rsp;
};

struct kernel_spec {
	enum armada_bench_method method;
	const char *label;
	bool is_hvx;
	size_t elem_size;
	uint32_t ops_per_elem;
};

static const struct kernel_spec g_kernels[] = {
	{ BENCH_METHOD_SAD_U8_SCALAR,  "uint8 SAD (scalar)",   false, 1, 2 },
	{ BENCH_METHOD_SAD_U8_HVX128,  "uint8 SAD (HVX 128B)", true,  1, 2 },
	{ BENCH_METHOD_DOT_S16_SCALAR, "int16 dot (scalar)",   false, 2, 2 },
	{ BENCH_METHOD_DOT_S16_HVX128, "int16 dot (HVX 128B)", true,  2, 2 },
	{ BENCH_METHOD_DOT_S8_HVX128,  "int8 MAC  (HVX 128B)", true,  1, 2 },
};

static uint64_t now_ns(void)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC_RAW, &now);
	return (uint64_t)now.tv_sec * 1000000000ull + (uint64_t)now.tv_nsec;
}

static uint64_t median_u64(uint64_t *samples, int count)
{
	for (int i = 1; i < count; i++) {
		uint64_t value = samples[i];
		int j = i;

		while (j > 0 && samples[j - 1] > value) {
			samples[j] = samples[j - 1];
			j--;
		}
		samples[j] = value;
	}
	return samples[count / 2];
}

static void pin_to_cpu(int preferred_cpu)
{
	cpu_set_t cpus;

	if (preferred_cpu < 0)
		return;
	CPU_ZERO(&cpus);
	CPU_SET(preferred_cpu, &cpus);
	if (sched_setaffinity(0, sizeof(cpus), &cpus) != 0)
		fprintf(stderr, "Note: could not pin to CPU %d (%s)\n",
			preferred_cpu, strerror(errno));
}

static int alloc_session_buffer(struct bench_session *s, struct dma_buffer *b,
				size_t size, bool map_static)
{
	memset(b, 0, sizeof(*b));
	b->fd = -1;
	b->size = size;

	if (s->mode == MODE_LIBCDSPRPC && s->rpcmem_alloc) {
		b->ptr = s->rpcmem_alloc(RPCMEM_HEAP_ID_SYSTEM,
					 RPCMEM_DEFAULT_FLAGS, (int)size);
		if (b->ptr) {
			b->from_rpcmem = true;
			return 0;
		}
	}

	if (s->fd >= 0) {
		struct fastrpc_alloc_dma_buf req = {
			.fd = -1,
			.flags = 0,
			.size = size,
		};

		if (ioctl(s->fd, FASTRPC_IOCTL_ALLOC_DMA_BUFF, &req) == 0 &&
		    req.fd >= 0) {
			void *va = mmap(NULL, size, PROT_READ | PROT_WRITE,
					MAP_SHARED, req.fd, 0);

			if (va != MAP_FAILED) {
				b->ptr = va;
				b->fd = req.fd;
				if (map_static) {
					struct fastrpc_mem_map mreq = {
						.version = 0,
						.fd = b->fd,
						.offset = 0,
						.flags = FASTRPC_MAP_STATIC,
						.vaddrin = (uint64_t)(uintptr_t)va,
						.length = size,
						.attrs = 0,
					};

					if (ioctl(s->fd, FASTRPC_IOCTL_MEM_MAP,
						  &mreq) == 0) {
						b->raddr = mreq.vaddrout;
						b->mapped_dsp = true;
					}
				}
				return 0;
			}
			close(req.fd);
		}
	}

	if (posix_memalign(&b->ptr, 128, size) != 0)
		return -1;
	return 0;
}

static void free_session_buffer(struct bench_session *s, struct dma_buffer *b)
{
	if (!b->ptr)
		return;
	if (b->from_rpcmem && s->rpcmem_free) {
		s->rpcmem_free(b->ptr);
	} else if (b->fd >= 0) {
		if (b->mapped_dsp && s->fd >= 0) {
			struct fastrpc_mem_unmap ureq = {
				.version = 0,
				.fd = b->fd,
				.vaddr = b->raddr,
				.length = b->size,
			};

			(void)ioctl(s->fd, FASTRPC_IOCTL_MEM_UNMAP, &ureq);
		}
		munmap(b->ptr, b->size);
		close(b->fd);
	} else {
		free(b->ptr);
	}
	memset(b, 0, sizeof(*b));
	b->fd = -1;
}

static int raw_remotectl_open(int fd, const char *name, uint32_t *out_handle)
{
	uint32_t namelen = (uint32_t)strlen(name) + 1u;
	uint32_t out_vals[2] = { 0, 0 };
	char err_str[256] = { 0 };
	struct fastrpc_invoke_args args[4] = {
		{ (uint64_t)(uintptr_t)&namelen, sizeof(namelen), -1, 0 },
		{ (uint64_t)(uintptr_t)name, namelen, -1, 0 },
		{ (uint64_t)(uintptr_t)out_vals, sizeof(out_vals), -1, 0 },
		{ (uint64_t)(uintptr_t)err_str, sizeof(err_str), -1, 0 },
	};
	struct fastrpc_invoke inv = {
		.handle = 0,
		.sc = RPC_SCALARS_MAKE(0, 2, 2),
		.args = (uint64_t)(uintptr_t)args,
	};

	if (ioctl(fd, FASTRPC_IOCTL_INVOKE, &inv) != 0 || out_vals[1] != 0)
		return -1;
	*out_handle = out_vals[0];
	return 0;
}

static int set_session_poll_mode(struct bench_session *s, bool enable)
{
	if (s->mode == MODE_LIBCDSPRPC) {
		struct remote_rpc_control_latency lat = {
			.enable = enable ? RPC_POLL_QOS : RPC_DISABLE_QOS,
			.latency = 1000,
		};

		if (!s->h64_control)
			return -1;
		if (s->h64_control(s->handle64, DSPRPC_CONTROL_LATENCY,
				   &lat, sizeof(lat)) != 0)
			return -1;
		s->poll_enabled = enable;
		return 0;
	}

	if (s->fd < 0)
		return -1;

	struct fastrpc_ioctl_set_option opt = {
		.req = FASTRPC_POLL_MODE,
		.value = enable ? 1u : 0u,
	};

	if (ioctl(s->fd, FASTRPC_IOCTL_SET_OPTION, &opt) != 0)
		return -1;

	if (!s->has_proc_handle) {
		if (raw_remotectl_open(s->fd, "adsp_current_process",
				       &s->proc_handle32) == 0)
			s->has_proc_handle = true;
	}
	if (s->has_proc_handle) {
		uint32_t poll_params[2] = { enable ? 1u : 0u, 10000u };
		struct fastrpc_invoke_args args[1] = {
			{ (uint64_t)(uintptr_t)poll_params,
			  sizeof(poll_params), -1, 0 },
		};
		struct fastrpc_invoke inv = {
			.handle = s->proc_handle32,
			.sc = RPC_SCALARS_MAKE(7, 1, 0),
			.args = (uint64_t)(uintptr_t)args,
		};

		if (ioctl(s->fd, FASTRPC_IOCTL_INVOKE, &inv) != 0) {
			opt.value = 0;
			(void)ioctl(s->fd, FASTRPC_IOCTL_SET_OPTION, &opt);
			return -1;
		}
	}

	s->poll_enabled = enable;
	return 0;
}

static int invoke_bench(struct bench_session *s, uint32_t method,
			const struct bench_request *req,
			struct bench_response *rsp)
{
	memcpy(s->buf_req.ptr, req, sizeof(*req));
	memset(s->buf_rsp.ptr, 0, sizeof(*rsp));

	if (s->mode == MODE_LIBCDSPRPC) {
		union cdsprpc_arg args[4];
		uint32_t sc = RPC_SCALARS_MAKE(method + 2u, 3, 1);
		int rc;

		args[0].buf.pv = s->buf_req.ptr;
		args[0].buf.len = sizeof(*req);
		args[1].buf.pv = s->buf_a.ptr;
		args[1].buf.len = BUFFER_BYTES;
		args[2].buf.pv = s->buf_b.ptr;
		args[2].buf.len = BUFFER_BYTES;
		args[3].buf.pv = s->buf_rsp.ptr;
		args[3].buf.len = sizeof(*rsp);

		rc = s->h64_invoke(s->handle64, sc, args);
		if (rc != 0)
			return rc;
		memcpy(rsp, s->buf_rsp.ptr, sizeof(*rsp));
		return 0;
	}

	struct fastrpc_invoke_args args[4] = {
		{ (uint64_t)(uintptr_t)s->buf_req.ptr, sizeof(*req),
		  s->buf_req.fd, 0 },
		{ (uint64_t)(uintptr_t)s->buf_a.ptr, BUFFER_BYTES,
		  s->buf_a.fd, 0 },
		{ (uint64_t)(uintptr_t)s->buf_b.ptr, BUFFER_BYTES,
		  s->buf_b.fd, 0 },
		{ (uint64_t)(uintptr_t)s->buf_rsp.ptr, sizeof(*rsp),
		  s->buf_rsp.fd, 0 },
	};
	struct fastrpc_invoke inv = {
		.handle = s->handle32,
		.sc = RPC_SCALARS_MAKE(method, 3, 1),
		.args = (uint64_t)(uintptr_t)args,
	};
	int rc = ioctl(s->fd, FASTRPC_IOCTL_INVOKE, &inv);

	if (rc != 0)
		return rc;
	memcpy(rsp, s->buf_rsp.ptr, sizeof(*rsp));
	return 0;
}

static int init_libcdsprpc(struct bench_session *s, const char *dsp_dir,
			   bool signed_pd)
{
	static const char *const names[] = { "libcdsprpc.so", "libcdsprpc.so.1" };
	const char *uri =
		"file:///libarmada_bench_skel.so?armada_bench_skel_handle_invoke&_modver=1.0&_dom=cdsp";

	if (dsp_dir && *dsp_dir) {
		setenv("DSP_LIBRARY_PATH", dsp_dir, 1);
		setenv("ADSP_LIBRARY_PATH", dsp_dir, 1);
	}

	for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		s->dl_handle = dlopen(names[i], RTLD_NOW);
		if (s->dl_handle)
			break;
	}
	if (!s->dl_handle)
		return -1;

	s->session_control = (remote_session_control_fn)dlsym(
		s->dl_handle, "remote_session_control");
	s->h64_open = (remote_handle64_open_fn)dlsym(
		s->dl_handle, "remote_handle64_open");
	s->h64_invoke = (remote_handle64_invoke_fn)dlsym(
		s->dl_handle, "remote_handle64_invoke");
	s->h64_close = (remote_handle64_close_fn)dlsym(
		s->dl_handle, "remote_handle64_close");
	s->h64_control = (remote_handle64_control_fn)dlsym(
		s->dl_handle, "remote_handle64_control");
	s->rpcmem_alloc = (rpcmem_alloc_fn)dlsym(s->dl_handle, "rpcmem_alloc");
	s->rpcmem_free = (rpcmem_free_fn)dlsym(s->dl_handle, "rpcmem_free");

	if (!s->h64_open || !s->h64_invoke || !s->h64_close) {
		dlclose(s->dl_handle);
		s->dl_handle = NULL;
		return -1;
	}

	if (!signed_pd && s->session_control) {
		struct remote_rpc_control_unsigned_module umod = {
			.domain = CDSP_DOMAIN_ID,
			.enable = 1,
		};

		(void)s->session_control(DSPRPC_CONTROL_UNSIGNED_MODULE,
					 &umod, sizeof(umod));
	}

	int rc = s->h64_open(uri, &s->handle64);

	if (rc != 0) {
		fprintf(stderr, "libcdsprpc remote_handle64_open failed: 0x%08x\n",
			(uint32_t)rc);
		dlclose(s->dl_handle);
		s->dl_handle = NULL;
		return -1;
	}

	s->mode = MODE_LIBCDSPRPC;
	return 0;
}

static int init_fd_session(struct bench_session *s, int fd, bool use_hexagonrpc)
{
	const char *mod_name = "armada_bench";

	s->fd = fd;
	if (use_hexagonrpc) {
		const struct hexagonrpc_method open_method = { 0, 0, 1, 2, 1 };
		fastrpc2_fn fastrpc2;
		char error[256] = { 0 };
		int32_t remote_error = 0;

		s->dl_handle = dlopen("libhexagonrpc.so.0.5", RTLD_NOW);
		if (s->dl_handle) {
			fastrpc2 = (fastrpc2_fn)dlsym(s->dl_handle, "fastrpc2");
			if (fastrpc2) {
				for (int attempt = 0; attempt < 10; attempt++) {
					if (!fastrpc2(&open_method, fd, 0,
						      (uint32_t)strlen(mod_name) + 1u,
						      mod_name, &s->handle32,
						      &remote_error,
						      (uint32_t)sizeof(error),
						      error) &&
					    !remote_error) {
						s->mode = MODE_HEXAGONRPC;
						return 0;
					}
					usleep(100000);
				}
				fprintf(stderr,
					"CDSP module open failed: dsp=0x%08x %s\n",
					(uint32_t)remote_error, error);
				return -1;
			}
		}
	}

	for (int attempt = 0; attempt < 10; attempt++) {
		if (raw_remotectl_open(fd, mod_name, &s->handle32) == 0) {
			s->mode = MODE_DIRECT;
			return 0;
		}
		usleep(100000);
	}

	fprintf(stderr, "Direct remotectl open(%s) failed (errno=%d)\n",
		mod_name, errno);
	return -1;
}

static const char *find_default_shell(const char *override_path)
{
	static const char *const candidates[] = {
		"/usr/share/hexagon-dsp/sm7125/Xiaomi/miatoll/dsp/cdsp/fastrpc_shell_unsigned_3",
		"/usr/share/qcom/sm7125/Xiaomi/miatoll/dsp/cdsp/fastrpc_shell_unsigned_3",
		"./fastrpc_shell_unsigned_3",
	};

	if (override_path && access(override_path, R_OK) == 0)
		return override_path;
	for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
		if (access(candidates[i], R_OK) == 0)
			return candidates[i];
	}
	return NULL;
}

static int respawn_under_hexagonrpcd(int argc, char **argv,
				     const char *dev_path,
				     const char *shell_path,
				     const char *dsp_dir)
{
	char self_cmd[2048];
	size_t off = 0;
	const char *shell = find_default_shell(shell_path);
	const char *root = (dsp_dir && *dsp_dir) ? dsp_dir : ".";

	if (!shell) {
		fprintf(stderr,
			"Direct mode requires fastrpc_shell_unsigned_3 (--shell PATH)\n");
		return 1;
	}

	int n = snprintf(self_cmd, sizeof(self_cmd), "%s --direct-fd", argv[0]);

	if (n < 0 || (size_t)n >= sizeof(self_cmd))
		return 1;
	off = (size_t)n;
	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--direct") == 0)
			continue;
		n = snprintf(self_cmd + off, sizeof(self_cmd) - off, " %s",
			     argv[i]);
		if (n < 0 || (size_t)n >= sizeof(self_cmd) - off)
			return 1;
		off += (size_t)n;
	}

	execlp("hexagonrpcd", "hexagonrpcd",
	       "-f", dev_path,
	       "-d", "cdsp",
	       "-u",
	       "-c", shell,
	       "-R", root,
	       "-p", self_cmd,
	       (char *)NULL);
	perror("exec hexagonrpcd for direct ioctl session");
	return 1;
}

static uint64_t run_cpu_reference(enum armada_bench_method method,
				  const uint8_t *a, const uint8_t *b,
				  uint32_t count, uint32_t rounds)
{
	switch (method) {
	case BENCH_METHOD_SAD_U8_SCALAR:
	case BENCH_METHOD_SAD_U8_HVX128:
		return sad_u8(a, b, count, rounds);
	case BENCH_METHOD_DOT_S16_SCALAR:
	case BENCH_METHOD_DOT_S16_HVX128:
		return (uint64_t)dot_s16((const int16_t *)a,
					 (const int16_t *)b, count, rounds);
	case BENCH_METHOD_DOT_S8_HVX128:
		return (uint64_t)dot_s8((const int8_t *)a,
					(const int8_t *)b, count, rounds);
	default:
		return 0;
	}
}

static int measure_empty_rpc_us(struct bench_session *s, uint64_t *out_us)
{
	uint64_t samples[SAMPLES];
	struct bench_request req = {
		.count = 0,
		.rounds = 0,
		.power_corner = BENCH_CORNER_DEFAULT,
		.flags = 0,
	};
	struct bench_response rsp;

	for (int i = -2; i < SAMPLES; i++) {
		uint64_t start = now_ns();
		int rc = invoke_bench(s, BENCH_METHOD_SAD_U8_SCALAR, &req, &rsp);
		uint64_t end = now_ns();

		if (rc != 0)
			return rc;
		if (i >= 0)
			samples[i] = end - start;
	}
	*out_us = median_u64(samples, SAMPLES) / 1000ull;
	return 0;
}

static int run_kernel_bench(struct bench_session *s,
			    const struct kernel_spec *spec,
			    uint32_t power_corner,
			    uint64_t *out_dsp_us)
{
	uint64_t cpu_samples[SAMPLES];
	uint64_t rpc_samples[SAMPLES];
	uint64_t dsp_samples[SAMPLES];
	uint32_t count = (uint32_t)(BUFFER_BYTES / spec->elem_size);
	struct bench_request req = {
		.count = count,
		.rounds = ROUNDS,
		.power_corner = power_corner,
		.flags = spec->is_hvx ? BENCH_REQ_HVX_POWER : 0u,
	};
	struct bench_response rsp = { 0 };
	uint64_t cpu_result = 0;

	for (int i = -1; i < SAMPLES; i++) {
		uint64_t start = now_ns();

		__asm__ volatile("" ::: "memory");
		cpu_result = run_cpu_reference(spec->method,
					       (const uint8_t *)s->buf_a.ptr,
					       (const uint8_t *)s->buf_b.ptr,
					       count, ROUNDS);
		__asm__ volatile("" ::: "memory");
		uint64_t end = now_ns();

		if (i >= 0)
			cpu_samples[i] = end - start;
	}

	for (int i = -1; i < SAMPLES; i++) {
		uint64_t start = now_ns();
		int rc = invoke_bench(s, spec->method, &req, &rsp);
		uint64_t end = now_ns();

		if (rc != 0) {
			fprintf(stderr, "%s RPC failed: rc=0x%08x errno=%d\n",
				spec->label, (uint32_t)rc, errno);
			return -1;
		}
		if (rsp.result != cpu_result) {
			fprintf(stderr,
				"%s mismatch: A76=%llu CDSP=%llu\n",
				spec->label,
				(unsigned long long)cpu_result,
				(unsigned long long)rsp.result);
			return -1;
		}
		if (i >= 0) {
			rpc_samples[i] = end - start;
			dsp_samples[i] = rsp.dsp_time_us ?
				(rsp.dsp_time_us * 1000ull) : (end - start);
		}
	}

	uint64_t cpu_ns = median_u64(cpu_samples, SAMPLES);
	uint64_t rpc_ns = median_u64(rpc_samples, SAMPLES);
	uint64_t dsp_ns = median_u64(dsp_samples, SAMPLES);
	double total_ops = (double)count * (double)ROUNDS * (double)spec->ops_per_elem;
	double total_bytes = 2.0 * (double)BUFFER_BYTES * (double)ROUNDS;
	double dsp_gops = dsp_ns ? (total_ops / (double)dsp_ns) : 0.0;
	double dsp_gbps = dsp_ns ? (total_bytes / (double)dsp_ns) : 0.0;
	double a76_gops = cpu_ns ? (total_ops / (double)cpu_ns) : 0.0;

	if (out_dsp_us)
		*out_dsp_us = dsp_ns / 1000ull;

	printf("%-22s A76=%6llu us (%5.2f GOPS) | CDSP=%6llu us (%6.2f GOPS, %5.2f GB/s) | CDSP+RPC=%6llu us\n",
	       spec->label,
	       (unsigned long long)(cpu_ns / 1000ull), a76_gops,
	       (unsigned long long)(dsp_ns / 1000ull), dsp_gops, dsp_gbps,
	       (unsigned long long)(rpc_ns / 1000ull));
	fflush(stdout);
	return 0;
}

static void print_usage(const char *prog)
{
	fprintf(stderr,
		"Usage: %s [options]\n"
		"  --libcdsprpc          Use Qualcomm libcdsprpc.so client backend\n"
		"  --direct              Use direct /dev/fastrpc-cdsp ioctl backend\n"
		"  --hexagonrpc          Use HEXAGONRPC_FD + libhexagonrpc backend\n"
		"  -d, --device PATH     FastRPC device node (default: /dev/fastrpc-cdsp)\n"
		"  --shell PATH          Unsigned V66 shell path for --direct\n"
		"  --dsp-dir DIR         Directory containing libarmada_bench_skel.so\n"
		"  --corner MODE         HAP DCVS vote: turbo (default), nominal, default\n"
		"  --no-poll             Skip FastRPC poll-mode latency comparison\n"
		"  --signed              Open signed CDSP PD instead of unsigned PD\n"
		"  --cpu N               Pin host thread to CPU N (default: 7)\n",
		prog);
}

int main(int argc, char **argv)
{
	enum transport_mode requested_mode = MODE_AUTO;
	const char *dev_path = "/dev/fastrpc-cdsp";
	const char *shell_path = NULL;
	const char *dsp_dir = NULL;
	uint32_t power_corner = BENCH_CORNER_TURBO;
	bool test_poll = true;
	bool signed_pd = false;
	bool direct_fd_child = false;
	int cpu_id = 7;

	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--libcdsprpc") == 0) {
			requested_mode = MODE_LIBCDSPRPC;
		} else if (strcmp(argv[i], "--direct") == 0) {
			requested_mode = MODE_DIRECT;
		} else if (strcmp(argv[i], "--direct-fd") == 0) {
			requested_mode = MODE_DIRECT;
			direct_fd_child = true;
		} else if (strcmp(argv[i], "--hexagonrpc") == 0) {
			requested_mode = MODE_HEXAGONRPC;
		} else if ((strcmp(argv[i], "-d") == 0 ||
			    strcmp(argv[i], "--device") == 0) && i + 1 < argc) {
			dev_path = argv[++i];
		} else if (strcmp(argv[i], "--shell") == 0 && i + 1 < argc) {
			shell_path = argv[++i];
		} else if (strcmp(argv[i], "--dsp-dir") == 0 && i + 1 < argc) {
			dsp_dir = argv[++i];
		} else if (strcmp(argv[i], "--corner") == 0 && i + 1 < argc) {
			const char *c = argv[++i];

			if (strcmp(c, "turbo") == 0)
				power_corner = BENCH_CORNER_TURBO;
			else if (strcmp(c, "nominal") == 0)
				power_corner = BENCH_CORNER_NOMINAL;
			else
				power_corner = BENCH_CORNER_DEFAULT;
		} else if (strcmp(argv[i], "--no-poll") == 0) {
			test_poll = false;
		} else if (strcmp(argv[i], "--signed") == 0) {
			signed_pd = true;
		} else if (strcmp(argv[i], "--cpu") == 0 && i + 1 < argc) {
			cpu_id = atoi(argv[++i]);
		} else if (strcmp(argv[i], "-h") == 0 ||
			   strcmp(argv[i], "--help") == 0) {
			print_usage(argv[0]);
			return 0;
		} else {
			print_usage(argv[0]);
			return 1;
		}
	}

	const char *fd_env = getenv("HEXAGONRPC_FD");

	if (requested_mode == MODE_DIRECT && !fd_env && !direct_fd_child)
		return respawn_under_hexagonrpcd(argc, argv, dev_path,
						 shell_path, dsp_dir);

	pin_to_cpu(cpu_id);

	struct bench_session session;

	memset(&session, 0, sizeof(session));
	session.fd = -1;

	if (requested_mode == MODE_HEXAGONRPC ||
	    (requested_mode == MODE_AUTO && fd_env)) {
		if (!fd_env) {
			fprintf(stderr, "HEXAGONRPC_FD is not set\n");
			return 1;
		}
		if (init_fd_session(&session, atoi(fd_env), true) != 0)
			return 1;
	} else if (requested_mode == MODE_DIRECT) {
		if (!fd_env) {
			fprintf(stderr, "Direct ioctl session missing HEXAGONRPC_FD\n");
			return 1;
		}
		if (init_fd_session(&session, atoi(fd_env), false) != 0)
			return 1;
	} else if (requested_mode == MODE_LIBCDSPRPC) {
		if (init_libcdsprpc(&session, dsp_dir, signed_pd) != 0)
			return 1;
	} else {
		if (init_libcdsprpc(&session, dsp_dir, signed_pd) != 0)
			return respawn_under_hexagonrpcd(argc, argv, dev_path,
							 shell_path, dsp_dir);
	}

	int ret = 1;

	if (alloc_session_buffer(&session, &session.buf_req,
				 sizeof(struct bench_request), false) != 0 ||
	    alloc_session_buffer(&session, &session.buf_a,
				 BUFFER_BYTES, true) != 0 ||
	    alloc_session_buffer(&session, &session.buf_b,
				 BUFFER_BYTES, true) != 0 ||
	    alloc_session_buffer(&session, &session.buf_rsp,
				 sizeof(struct bench_response), false) != 0) {
		fprintf(stderr, "Failed to allocate FastRPC buffers\n");
		goto cleanup;
	}

	uint8_t *a = (uint8_t *)session.buf_a.ptr;
	uint8_t *b = (uint8_t *)session.buf_b.ptr;
	uint32_t rng = 0x7125u;

	for (uint32_t i = 0; i < BUFFER_BYTES; i++) {
		rng ^= rng << 13;
		rng ^= rng >> 17;
		rng ^= rng << 5;
		a[i] = (uint8_t)rng;
		b[i] = (uint8_t)(rng >> 8);
	}

	struct bench_request pwr_req = {
		.count = 0,
		.rounds = 0,
		.power_corner = power_corner,
		.flags = BENCH_REQ_HVX_POWER,
	};
	struct bench_response pwr_rsp = { 0 };

	if (invoke_bench(&session, BENCH_METHOD_POWER_CONFIG,
			 &pwr_req, &pwr_rsp) != 0) {
		fprintf(stderr, "HAP power configuration RPC failed\n");
		goto cleanup;
	}

	const char *mode_str =
		(session.mode == MODE_LIBCDSPRPC) ? "libcdsprpc.so" :
		(session.mode == MODE_HEXAGONRPC) ? "hexagonrpcd" : "direct-ioctl";

	printf("Hexagon 692 CDSP benchmark (%s, static-mmap=%s)\n",
	       mode_str, session.buf_a.mapped_dsp ? "yes" :
	       (session.buf_a.from_rpcmem ? "rpcmem" : "no"));
	printf("HAP power vote: rc=%d corner=%u CDSP-clk=%.1f MHz HVX-units=0x%x (128B=%u, 64B=%u)\n",
	       pwr_rsp.power_status, power_corner,
	       (double)pwr_rsp.dsp_clk_hz / 1e6,
	       pwr_rsp.hvx_units,
	       (pwr_rsp.hvx_units >> 8) & 0xffu,
	       pwr_rsp.hvx_units & 0xffu);

	uint64_t irq_empty_us = 0;
	uint64_t poll_empty_us = 0;

	if (measure_empty_rpc_us(&session, &irq_empty_us) != 0) {
		fprintf(stderr, "Interrupt-mode empty RPC failed\n");
		goto cleanup;
	}

	if (test_poll && set_session_poll_mode(&session, true) == 0) {
		if (measure_empty_rpc_us(&session, &poll_empty_us) == 0) {
			printf("Empty-RPC turnaround: interrupt=%llu us | poll-mode=%llu us\n",
			       (unsigned long long)irq_empty_us,
			       (unsigned long long)poll_empty_us);
		} else {
			printf("Empty-RPC turnaround: interrupt=%llu us | poll-mode=failed\n",
			       (unsigned long long)irq_empty_us);
			(void)set_session_poll_mode(&session, false);
		}
	} else {
		printf("Empty-RPC turnaround: interrupt=%llu us | poll-mode=%s\n",
		       (unsigned long long)irq_empty_us,
		       test_poll ? "unsupported" : "skipped");
	}
	fflush(stdout);

	uint64_t dsp_times[5] = { 0 };

	for (size_t i = 0; i < sizeof(g_kernels) / sizeof(g_kernels[0]); i++) {
		if (run_kernel_bench(&session, &g_kernels[i],
				     power_corner, &dsp_times[i]) != 0)
			goto cleanup;
	}

	if (dsp_times[1] > 0 && dsp_times[3] > 0) {
		printf("HVX 128B speedup vs CDSP scalar: uint8-SAD=%.2fx | int16-dot=%.2fx\n",
		       (double)dsp_times[0] / (double)dsp_times[1],
		       (double)dsp_times[2] / (double)dsp_times[3]);
	}

	ret = 0;

cleanup:
	if (session.poll_enabled)
		(void)set_session_poll_mode(&session, false);
	free_session_buffer(&session, &session.buf_rsp);
	free_session_buffer(&session, &session.buf_b);
	free_session_buffer(&session, &session.buf_a);
	free_session_buffer(&session, &session.buf_req);
	if (session.mode == MODE_LIBCDSPRPC && session.h64_close && session.handle64)
		(void)session.h64_close(session.handle64);
	if (session.dl_handle)
		dlclose(session.dl_handle);
	return ret;
}
