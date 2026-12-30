#include <stddef.h>
#include <stdint.h>

#include "bench_common.h"

struct remote_buf {
	void *data;
	size_t length;
};

union remote_arg {
	struct remote_buf buf;
	uint32_t h32;
	uint64_t h64;
};

#define RPC_SC_METHOD(sc) (((sc) >> 24) & 0x1fu)
#define RPC_SC_INBUFS(sc) (((sc) >> 16) & 0xffu)
#define RPC_SC_OUTBUFS(sc) (((sc) >> 8) & 0xffu)
#define RPC_SC_OUTHANDLES(sc) ((sc) & 0x0fu)

#define AEE_EBADPARM 14
#define AEE_EUNSUPPORTED 20

/*
 * Freestanding Hexagon V66 HAP power and QuRT HVX ABI subset.
 * Field sizes follow Hexagon's short-enum ABI (1-byte enums where values fit
 * in uint8_t) and are checked at compile time against the SDK layout.
 */
enum hap_power_request_type {
	HAP_POWER_SET_MIPS_BW = 1,
	HAP_POWER_SET_HVX = 2,
	HAP_POWER_SET_APPTYPE = 3,
	HAP_POWER_SET_DCVS_V2 = 7,
	HAP_POWER_SET_DCVS_V3 = 12,
};

enum hap_power_response_type {
	HAP_POWER_GET_MAX_MIPS = 1,
	HAP_POWER_GET_CLK_FREQ = 4,
};

enum hap_dcvs_vcorner {
	HAP_DCVS_VCORNER_DISABLE = 0,
	HAP_DCVS_VCORNER_SVS2 = 1,
	HAP_DCVS_VCORNER_SVS = 2,
	HAP_DCVS_VCORNER_SVS_PLUS = 3,
	HAP_DCVS_VCORNER_NOM = 4,
	HAP_DCVS_VCORNER_NOM_PLUS = 5,
	HAP_DCVS_VCORNER_TURBO = 6,
	HAP_DCVS_VCORNER_TURBO_PLUS = 7,
	HAP_DCVS_VCORNER_MAX = 255,
};

#define HAP_POWER_COMPUTE_CLIENT_CLASS 0x04u
#define HAP_DCVS_V2_ADJUST_UP_DOWN 0x01u
#define HAP_DCVS_V2_PERFORMANCE_MODE 0x10u
#define QURT_HVX_MODE_128B 1

struct hap_power_mips_bw {
	uint8_t set_mips;
	uint32_t mips_per_thread;
	uint32_t mips_total;
	uint8_t set_bus_bw;
	uint64_t bw_byte_per_sec;
	uint16_t bus_bw_usage_pct;
	uint8_t set_latency;
	int32_t latency;
};

struct hap_dcvs_corners {
	uint8_t target_corner;
	uint8_t min_corner;
	uint8_t max_corner;
	uint32_t reserved[3];
};

struct hap_power_dcvs_v2 {
	uint8_t dcvs_enable;
	uint8_t dcvs_option;
	uint8_t set_latency;
	uint32_t latency;
	uint8_t set_dcvs_params;
	struct hap_dcvs_corners dcvs_params;
};

struct hap_power_dcvs_v3 {
	uint8_t set_dcvs_enable;
	uint8_t dcvs_enable;
	uint8_t dcvs_option;
	uint8_t set_latency;
	uint32_t latency;
	uint8_t set_core_params;
	struct hap_dcvs_corners core_params;
	uint8_t set_bus_params;
	struct hap_dcvs_corners bus_params;
	uint8_t set_dcvs_v3_params;
	uint32_t dcvs_v3_params[6];
	uint8_t set_sleep_disable;
	uint8_t sleep_disable;
};

typedef struct {
	uint8_t type;
	union {
		uint64_t pad[14];
		struct hap_power_mips_bw mips_bw;
		struct {
			uint8_t power_up;
		} hvx;
		uint8_t apptype;
		struct hap_power_dcvs_v2 dcvs_v2;
		struct hap_power_dcvs_v3 dcvs_v3;
	};
} HAP_power_request_t;

typedef struct {
	uint8_t type;
	union {
		uint64_t max_bus_bw;
		uint32_t max_mips;
		uint32_t clk_freq_hz;
	};
} HAP_power_response_t;

_Static_assert(sizeof(HAP_power_request_t) == 120 &&
	       _Alignof(HAP_power_request_t) == 8,
	       "HAP_power_request_t ABI");
_Static_assert(offsetof(HAP_power_request_t, hvx.power_up) == 8,
	       "HAP_power_request_t.hvx ABI");
_Static_assert(offsetof(HAP_power_request_t, apptype) == 8,
	       "HAP_power_request_t.apptype ABI");
_Static_assert(offsetof(HAP_power_request_t, dcvs_v2.latency) == 12,
	       "HAP_power_request_t.dcvs_v2.latency ABI");
_Static_assert(offsetof(HAP_power_request_t, dcvs_v2.dcvs_params.target_corner) == 20,
	       "HAP_power_request_t.dcvs_v2.dcvs_params ABI");
_Static_assert(offsetof(HAP_power_request_t, dcvs_v3.core_params.target_corner) == 20,
	       "HAP_power_request_t.dcvs_v3.core_params ABI");
_Static_assert(offsetof(HAP_power_request_t, dcvs_v3.bus_params.target_corner) == 40,
	       "HAP_power_request_t.dcvs_v3.bus_params ABI");
_Static_assert(offsetof(HAP_power_request_t, dcvs_v3.sleep_disable) == 85,
	       "HAP_power_request_t.dcvs_v3.sleep_disable ABI");
_Static_assert(sizeof(HAP_power_response_t) == 16 &&
	       _Alignof(HAP_power_response_t) == 8 &&
	       offsetof(HAP_power_response_t, clk_freq_hz) == 8,
	       "HAP_power_response_t ABI");

typedef int (*hap_power_set_fn)(void *ctx, HAP_power_request_t *req);
typedef int (*hap_power_get_fn)(void *ctx, HAP_power_response_t *rsp);
typedef int (*qurt_hvx_lock_fn)(int mode);
typedef int (*qurt_hvx_unlock_fn)(void);
typedef int (*qurt_hvx_get_units_fn)(void);

__attribute__((weak)) extern int HAP_power_set(void *ctx, HAP_power_request_t *req);
__attribute__((weak)) extern int HAP_power_get(void *ctx, HAP_power_response_t *rsp);
__attribute__((weak)) extern int qurt_hvx_lock(int mode);
__attribute__((weak)) extern int qurt_hvx_unlock(void);
__attribute__((weak)) extern int qurt_hvx_get_units(void);
__attribute__((weak)) extern void *dlsym(void *handle, const char *symbol);

static uint32_t g_power_ctx = 0x69207125u;

__attribute__((weak, visibility("hidden")))
void *memset(void *dst, int c, size_t n)
{
	uint8_t *p = (uint8_t *)dst;

	for (size_t i = 0; i < n; i++)
		p[i] = (uint8_t)c;
	return dst;
}

__attribute__((weak, visibility("hidden")))
void *memcpy(void *dst, const void *src, size_t n)
{
	uint8_t *d = (uint8_t *)dst;
	const uint8_t *s = (const uint8_t *)src;

	for (size_t i = 0; i < n; i++)
		d[i] = s[i];
	return dst;
}

static void zero_bytes(void *ptr, size_t len)
{
	volatile uint8_t *p = (volatile uint8_t *)ptr;

	for (size_t i = 0; i < len; i++)
		p[i] = 0;
}

static void *resolve_dsp_sym(void *weak_sym, const char *name)
{
	if (weak_sym)
		return weak_sym;
	if (dlsym) {
		void *sym = dlsym((void *)0, name);

		if (sym)
			return sym;
		return dlsym((void *)(intptr_t)-1, name);
	}
	return (void *)0;
}

static inline uint64_t dsp_now_us(void)
{
#ifdef __hexagon__
	uint64_t ticks = 0;

	/* Hexagon architectural 19.2 MHz timer in control register pair c31:30. */
	__asm__ volatile("%0 = c31:30" : "=r"(ticks));
	return (ticks * 10ull) / 192ull;
#else
	return 0;
#endif
}

static uint32_t query_dsp_clk_hz(void)
{
	hap_power_get_fn power_get =
		(hap_power_get_fn)resolve_dsp_sym((void *)HAP_power_get, "HAP_power_get");
	HAP_power_response_t rsp;

	if (!power_get)
		return 0;
	zero_bytes(&rsp, sizeof(rsp));
	rsp.type = HAP_POWER_GET_CLK_FREQ;
	if (power_get(&g_power_ctx, &rsp) != 0)
		return 0;
	return rsp.clk_freq_hz;
}

static uint32_t query_hvx_units(void)
{
	qurt_hvx_get_units_fn get_units =
		(qurt_hvx_get_units_fn)resolve_dsp_sym((void *)qurt_hvx_get_units,
						       "qurt_hvx_get_units");
	int units;

	if (!get_units)
		return 0;
	units = get_units();
	return units > 0 ? (uint32_t)units : 0;
}

static int32_t configure_dsp_power(uint32_t corner, uint32_t flags)
{
	hap_power_set_fn power_set =
		(hap_power_set_fn)resolve_dsp_sym((void *)HAP_power_set, "HAP_power_set");
	HAP_power_request_t req;
	uint8_t vcorner = HAP_DCVS_VCORNER_DISABLE;
	int rc;

	if (!power_set)
		return -3;

	zero_bytes(&req, sizeof(req));
	req.type = HAP_POWER_SET_APPTYPE;
	req.apptype = HAP_POWER_COMPUTE_CLIENT_CLASS;
	(void)power_set(&g_power_ctx, &req);

	zero_bytes(&req, sizeof(req));
	req.type = HAP_POWER_SET_HVX;
	req.hvx.power_up = (flags & BENCH_REQ_HVX_POWER) ? 1u : 0u;
	rc = power_set(&g_power_ctx, &req);
	if (rc != 0 && (flags & BENCH_REQ_HVX_POWER))
		return rc;

	if (corner == BENCH_CORNER_TURBO)
		vcorner = HAP_DCVS_VCORNER_TURBO;
	else if (corner == BENCH_CORNER_NOMINAL)
		vcorner = HAP_DCVS_VCORNER_NOM;

	if (vcorner == HAP_DCVS_VCORNER_DISABLE) {
		zero_bytes(&req, sizeof(req));
		req.type = HAP_POWER_SET_DCVS_V2;
		req.dcvs_v2.dcvs_enable = 1;
		req.dcvs_v2.dcvs_option = HAP_DCVS_V2_ADJUST_UP_DOWN;
		req.dcvs_v2.set_dcvs_params = 1;
		req.dcvs_v2.dcvs_params.target_corner = HAP_DCVS_VCORNER_DISABLE;
		req.dcvs_v2.dcvs_params.min_corner = HAP_DCVS_VCORNER_DISABLE;
		req.dcvs_v2.dcvs_params.max_corner = HAP_DCVS_VCORNER_DISABLE;
		return power_set(&g_power_ctx, &req);
	}

	/* Vote DCVS v2 voltage corner + sleep latency, with MIPS/BW vote alongside. */
	zero_bytes(&req, sizeof(req));
	req.type = HAP_POWER_SET_DCVS_V2;
	req.dcvs_v2.dcvs_enable = 1;
	req.dcvs_v2.dcvs_option = HAP_DCVS_V2_PERFORMANCE_MODE;
	req.dcvs_v2.set_latency = 1;
	req.dcvs_v2.latency = 10;
	req.dcvs_v2.set_dcvs_params = 1;
	req.dcvs_v2.dcvs_params.target_corner = vcorner;
	req.dcvs_v2.dcvs_params.min_corner = vcorner;
	req.dcvs_v2.dcvs_params.max_corner = HAP_DCVS_VCORNER_TURBO_PLUS;
	rc = power_set(&g_power_ctx, &req);

	zero_bytes(&req, sizeof(req));
	req.type = HAP_POWER_SET_MIPS_BW;
	req.mips_bw.set_mips = 1;
	req.mips_bw.mips_per_thread = (corner == BENCH_CORNER_TURBO) ? 1200u : 700u;
	req.mips_bw.mips_total = req.mips_bw.mips_per_thread * 4u;
	req.mips_bw.set_bus_bw = 1;
	req.mips_bw.bw_byte_per_sec = (corner == BENCH_CORNER_TURBO) ?
		12000000000ull : 6000000000ull;
	req.mips_bw.bus_bw_usage_pct = 100;
	req.mips_bw.set_latency = 1;
	req.mips_bw.latency = 10;
	if (rc != 0)
		rc = power_set(&g_power_ctx, &req);
	else
		(void)power_set(&g_power_ctx, &req);

	return rc;
}

#if defined(__HVX__) && (__HVX_LENGTH__ == 128)

typedef long HVX_Vector __attribute__((__vector_size__(128)))
	__attribute__((aligned(128)));
typedef long HVX_VectorPair __attribute__((__vector_size__(256)))
	__attribute__((aligned(256)));
typedef HVX_Vector HVX_UVector __attribute__((aligned(4)));

static inline uint64_t reduce_u32_v128(HVX_Vector v)
{
	uint32_t lanes[32] __attribute__((aligned(128)));
	uint64_t total = 0;

	*(HVX_Vector *)lanes = v;
	for (uint32_t i = 0; i < 32; i++)
		total += lanes[i];
	return total;
}

static inline int64_t reduce_s32_v128(HVX_Vector v)
{
	int32_t lanes[32] __attribute__((aligned(128)));
	int64_t total = 0;

	*(HVX_Vector *)lanes = v;
	for (uint32_t i = 0; i < 32; i++)
		total += lanes[i];
	return total;
}

static uint64_t sad_u8_hvx128(const uint8_t *a, const uint8_t *b,
			      uint32_t count, uint32_t rounds)
{
	const uint32_t ones = 0x01010101u;
	uint64_t sum = 0;

	for (uint32_t repeat = 0; repeat < rounds; repeat++) {
		HVX_Vector vacc0 = __builtin_HEXAGON_V6_vd0_128B();
		HVX_Vector vacc1 = __builtin_HEXAGON_V6_vd0_128B();
		HVX_Vector vacc2 = __builtin_HEXAGON_V6_vd0_128B();
		HVX_Vector vacc3 = __builtin_HEXAGON_V6_vd0_128B();
		uint32_t i = 0;

		for (; i + 512 <= count; i += 512) {
			HVX_Vector d0 = __builtin_HEXAGON_V6_vabsdiffub_128B(
				*(const HVX_UVector *)(a + i),
				*(const HVX_UVector *)(b + i));
			HVX_Vector d1 = __builtin_HEXAGON_V6_vabsdiffub_128B(
				*(const HVX_UVector *)(a + i + 128),
				*(const HVX_UVector *)(b + i + 128));
			HVX_Vector d2 = __builtin_HEXAGON_V6_vabsdiffub_128B(
				*(const HVX_UVector *)(a + i + 256),
				*(const HVX_UVector *)(b + i + 256));
			HVX_Vector d3 = __builtin_HEXAGON_V6_vabsdiffub_128B(
				*(const HVX_UVector *)(a + i + 384),
				*(const HVX_UVector *)(b + i + 384));

			vacc0 = __builtin_HEXAGON_V6_vrmpyub_acc_128B(vacc0, d0, ones);
			vacc1 = __builtin_HEXAGON_V6_vrmpyub_acc_128B(vacc1, d1, ones);
			vacc2 = __builtin_HEXAGON_V6_vrmpyub_acc_128B(vacc2, d2, ones);
			vacc3 = __builtin_HEXAGON_V6_vrmpyub_acc_128B(vacc3, d3, ones);
		}
		for (; i + 128 <= count; i += 128) {
			HVX_Vector d = __builtin_HEXAGON_V6_vabsdiffub_128B(
				*(const HVX_UVector *)(a + i),
				*(const HVX_UVector *)(b + i));

			vacc0 = __builtin_HEXAGON_V6_vrmpyub_acc_128B(vacc0, d, ones);
		}

		vacc0 = __builtin_HEXAGON_V6_vaddw_128B(vacc0, vacc1);
		vacc2 = __builtin_HEXAGON_V6_vaddw_128B(vacc2, vacc3);
		vacc0 = __builtin_HEXAGON_V6_vaddw_128B(vacc0, vacc2);
		sum += reduce_u32_v128(vacc0);

		for (; i < count; i++) {
			int32_t diff = (int32_t)a[i] - (int32_t)b[i];

			sum += (uint32_t)(diff < 0 ? -diff : diff);
		}
	}

	return sum;
}

static int64_t dot_s16_hvx128(const int16_t *a, const int16_t *b,
			      uint32_t count, uint32_t rounds)
{
	const HVX_Vector mask_lo16 = __builtin_HEXAGON_V6_lvsplatw_128B(0x0000ffff);
	int64_t sum = 0;

	for (uint32_t repeat = 0; repeat < rounds; repeat++) {
		HVX_Vector acc_lo = __builtin_HEXAGON_V6_vd0_128B();
		HVX_Vector acc_hi = __builtin_HEXAGON_V6_vd0_128B();
		uint32_t i = 0;

		/*
		 * Split each 32-bit int16*int16 product x into signed (x >> 16)
		 * and unsigned (x & 0xffff) lanes so 32-bit vector accumulators
		 * never overflow across up to 65536 vectors per round.
		 */
		for (; i + 64 <= count; i += 64) {
			HVX_VectorPair vp = __builtin_HEXAGON_V6_vmpyhv_128B(
				*(const HVX_UVector *)(a + i),
				*(const HVX_UVector *)(b + i));
			HVX_Vector plo = __builtin_HEXAGON_V6_lo_128B(vp);
			HVX_Vector phi = __builtin_HEXAGON_V6_hi_128B(vp);

			acc_lo = __builtin_HEXAGON_V6_vaddw_128B(
				acc_lo, __builtin_HEXAGON_V6_vand_128B(plo, mask_lo16));
			acc_lo = __builtin_HEXAGON_V6_vaddw_128B(
				acc_lo, __builtin_HEXAGON_V6_vand_128B(phi, mask_lo16));
			acc_hi = __builtin_HEXAGON_V6_vaddw_128B(
				acc_hi, __builtin_HEXAGON_V6_vasrw_128B(plo, 16));
			acc_hi = __builtin_HEXAGON_V6_vaddw_128B(
				acc_hi, __builtin_HEXAGON_V6_vasrw_128B(phi, 16));
		}

		sum += (reduce_s32_v128(acc_hi) << 16) +
		       (int64_t)reduce_u32_v128(acc_lo);

		for (; i < count; i++)
			sum += (int64_t)((int32_t)a[i] * (int32_t)b[i]);
	}

	return sum;
}

static int64_t dot_s8_hvx128(const int8_t *a, const int8_t *b,
			     uint32_t count, uint32_t rounds)
{
	int64_t sum = 0;

	for (uint32_t repeat = 0; repeat < rounds; repeat++) {
		HVX_Vector vacc0 = __builtin_HEXAGON_V6_vd0_128B();
		HVX_Vector vacc1 = __builtin_HEXAGON_V6_vd0_128B();
		HVX_Vector vacc2 = __builtin_HEXAGON_V6_vd0_128B();
		HVX_Vector vacc3 = __builtin_HEXAGON_V6_vd0_128B();
		uint32_t i = 0;

		/*
		 * V6_vrmpybv_acc computes 128 int8*int8 products per vector
		 * and accumulates 4 products per int32 lane (max 65536/vector).
		 */
		for (; i + 512 <= count; i += 512) {
			vacc0 = __builtin_HEXAGON_V6_vrmpybv_acc_128B(
				vacc0,
				*(const HVX_UVector *)(a + i),
				*(const HVX_UVector *)(b + i));
			vacc1 = __builtin_HEXAGON_V6_vrmpybv_acc_128B(
				vacc1,
				*(const HVX_UVector *)(a + i + 128),
				*(const HVX_UVector *)(b + i + 128));
			vacc2 = __builtin_HEXAGON_V6_vrmpybv_acc_128B(
				vacc2,
				*(const HVX_UVector *)(a + i + 256),
				*(const HVX_UVector *)(b + i + 256));
			vacc3 = __builtin_HEXAGON_V6_vrmpybv_acc_128B(
				vacc3,
				*(const HVX_UVector *)(a + i + 384),
				*(const HVX_UVector *)(b + i + 384));
		}
		for (; i + 128 <= count; i += 128) {
			vacc0 = __builtin_HEXAGON_V6_vrmpybv_acc_128B(
				vacc0,
				*(const HVX_UVector *)(a + i),
				*(const HVX_UVector *)(b + i));
		}

		vacc0 = __builtin_HEXAGON_V6_vaddw_128B(vacc0, vacc1);
		vacc2 = __builtin_HEXAGON_V6_vaddw_128B(vacc2, vacc3);
		vacc0 = __builtin_HEXAGON_V6_vaddw_128B(vacc0, vacc2);
		sum += reduce_s32_v128(vacc0);

		for (; i < count; i++)
			sum += (int32_t)a[i] * (int32_t)b[i];
	}

	return sum;
}

#endif /* __HVX__ && __HVX_LENGTH__ == 128 */

static int lock_hvx_128b(void)
{
	qurt_hvx_lock_fn lock_fn =
		(qurt_hvx_lock_fn)resolve_dsp_sym((void *)qurt_hvx_lock, "qurt_hvx_lock");

	if (!lock_fn)
		return 0;
	return lock_fn(QURT_HVX_MODE_128B);
}

static void unlock_hvx_128b(int lock_rc)
{
	qurt_hvx_unlock_fn unlock_fn =
		(qurt_hvx_unlock_fn)resolve_dsp_sym((void *)qurt_hvx_unlock, "qurt_hvx_unlock");

	if (lock_rc == 0 && unlock_fn)
		(void)unlock_fn();
}

static int dispatch_bench(uint32_t method, uint32_t sc, union remote_arg *args)
{
	struct bench_request req = { 0 };
	struct bench_response rsp = { 0 };
	const void *in_a;
	const void *in_b;
	uint64_t t0, t1;

	if (RPC_SC_INBUFS(sc) != 3 || RPC_SC_OUTBUFS(sc) != 1)
		return AEE_EBADPARM;

	if (args[0].buf.length == sizeof(struct bench_request)) {
		req = *(const struct bench_request *)args[0].buf.data;
	} else if (args[0].buf.length == 2 * sizeof(uint32_t)) {
		const uint32_t *legacy = (const uint32_t *)args[0].buf.data;

		req.count = legacy[0];
		req.rounds = legacy[1];
	} else {
		return AEE_EBADPARM;
	}

	if (args[3].buf.length != sizeof(struct bench_response) &&
	    args[3].buf.length != sizeof(uint64_t))
		return AEE_EBADPARM;

	in_a = args[1].buf.data;
	in_b = args[2].buf.data;

	if (method == BENCH_METHOD_POWER_CONFIG) {
		rsp.power_status = configure_dsp_power(req.power_corner, req.flags);
		rsp.dsp_clk_hz = query_dsp_clk_hz();
		rsp.hvx_units = query_hvx_units();
		goto write_out;
	}

	if (req.power_corner != BENCH_CORNER_DEFAULT || (req.flags & BENCH_REQ_HVX_POWER))
		rsp.power_status = configure_dsp_power(req.power_corner, req.flags);

	switch (method) {
	case BENCH_METHOD_SAD_U8_SCALAR:
		if (args[1].buf.length < req.count || args[2].buf.length < req.count)
			return AEE_EBADPARM;
		t0 = dsp_now_us();
		rsp.result = sad_u8((const uint8_t *)in_a, (const uint8_t *)in_b,
				    req.count, req.rounds);
		t1 = dsp_now_us();
		rsp.dsp_time_us = t1 - t0;
		break;

	case BENCH_METHOD_DOT_S16_SCALAR:
		if (args[1].buf.length / sizeof(int16_t) < req.count ||
		    args[2].buf.length / sizeof(int16_t) < req.count)
			return AEE_EBADPARM;
		t0 = dsp_now_us();
		rsp.result = (uint64_t)dot_s16((const int16_t *)in_a,
					       (const int16_t *)in_b,
					       req.count, req.rounds);
		t1 = dsp_now_us();
		rsp.dsp_time_us = t1 - t0;
		break;

#if defined(__HVX__) && (__HVX_LENGTH__ == 128)
	case BENCH_METHOD_SAD_U8_HVX128:
		if (args[1].buf.length < req.count || args[2].buf.length < req.count)
			return AEE_EBADPARM;
		rsp.hvx_lock_status = lock_hvx_128b();
		if (rsp.hvx_lock_status != 0)
			return AEE_EUNSUPPORTED;
		t0 = dsp_now_us();
		rsp.result = sad_u8_hvx128((const uint8_t *)in_a,
					   (const uint8_t *)in_b,
					   req.count, req.rounds);
		t1 = dsp_now_us();
		unlock_hvx_128b(rsp.hvx_lock_status);
		rsp.dsp_time_us = t1 - t0;
		break;

	case BENCH_METHOD_DOT_S16_HVX128:
		if (args[1].buf.length / sizeof(int16_t) < req.count ||
		    args[2].buf.length / sizeof(int16_t) < req.count)
			return AEE_EBADPARM;
		rsp.hvx_lock_status = lock_hvx_128b();
		if (rsp.hvx_lock_status != 0)
			return AEE_EUNSUPPORTED;
		t0 = dsp_now_us();
		rsp.result = (uint64_t)dot_s16_hvx128((const int16_t *)in_a,
						      (const int16_t *)in_b,
						      req.count, req.rounds);
		t1 = dsp_now_us();
		unlock_hvx_128b(rsp.hvx_lock_status);
		rsp.dsp_time_us = t1 - t0;
		break;

	case BENCH_METHOD_DOT_S8_HVX128:
		if (args[1].buf.length < req.count || args[2].buf.length < req.count)
			return AEE_EBADPARM;
		rsp.hvx_lock_status = lock_hvx_128b();
		if (rsp.hvx_lock_status != 0)
			return AEE_EUNSUPPORTED;
		t0 = dsp_now_us();
		rsp.result = (uint64_t)dot_s8_hvx128((const int8_t *)in_a,
						     (const int8_t *)in_b,
						     req.count, req.rounds);
		t1 = dsp_now_us();
		unlock_hvx_128b(rsp.hvx_lock_status);
		rsp.dsp_time_us = t1 - t0;
		break;
#endif

	default:
		return AEE_EUNSUPPORTED;
	}

	rsp.dsp_clk_hz = query_dsp_clk_hz();
	rsp.hvx_units = query_hvx_units();

write_out:
	if (args[3].buf.length == sizeof(struct bench_response))
		*(struct bench_response *)args[3].buf.data = rsp;
	else
		*(uint64_t *)args[3].buf.data = rsp.result;
	return 0;
}

__attribute__((visibility("default")))
int armada_bench_skel_invoke(uint32_t sc, union remote_arg *args)
{
	return dispatch_bench(RPC_SC_METHOD(sc), sc, args);
}

/*
 * Multi-domain QAIC entry point used by libcdsprpc.so remote_handle64_open()
 * with URI: file:///libarmada_bench_skel.so?armada_bench_skel_handle_invoke&_modver=1.0&_dom=cdsp
 * Method 0 is open, method 1 is close, and methods >= 2 map to bench methods 0..N.
 */
__attribute__((visibility("default")))
int armada_bench_skel_handle_invoke(uint64_t handle, uint32_t sc, union remote_arg *args)
{
	uint32_t method = RPC_SC_METHOD(sc);

	(void)handle;
	if (method == 0) {
		uint32_t out_idx = RPC_SC_INBUFS(sc) + RPC_SC_OUTBUFS(sc);

		if (RPC_SC_OUTHANDLES(sc) >= 1)
			args[out_idx].h64 = 0x69207125ull;
		return 0;
	}
	if (method == 1) {
		(void)configure_dsp_power(BENCH_CORNER_DEFAULT, 0);
		return 0;
	}
	return dispatch_bench(method - 2u, sc, args);
}
