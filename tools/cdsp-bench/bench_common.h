#ifndef ARMADA_CDSP_BENCH_COMMON_H
#define ARMADA_CDSP_BENCH_COMMON_H

#include <stddef.h>
#include <stdint.h>

enum armada_bench_method {
	BENCH_METHOD_SAD_U8_SCALAR = 0,
	BENCH_METHOD_DOT_S16_SCALAR = 1,
	BENCH_METHOD_SAD_U8_HVX128 = 2,
	BENCH_METHOD_DOT_S16_HVX128 = 3,
	BENCH_METHOD_DOT_S8_HVX128 = 4,
	BENCH_METHOD_POWER_CONFIG = 5,
};

enum armada_bench_power_corner {
	BENCH_CORNER_DEFAULT = 0,
	BENCH_CORNER_NOMINAL = 1,
	BENCH_CORNER_TURBO = 2,
};

#define BENCH_REQ_HVX_POWER (1u << 0)

struct bench_request {
	uint32_t count;
	uint32_t rounds;
	uint32_t power_corner;
	uint32_t flags;
};

struct bench_response {
	uint64_t result;
	uint64_t dsp_time_us;
	uint32_t dsp_clk_hz;
	uint32_t hvx_units;
	int32_t power_status;
	int32_t hvx_lock_status;
};

_Static_assert(sizeof(struct bench_request) == 16, "bench_request ABI");
_Static_assert(sizeof(struct bench_response) == 32, "bench_response ABI");

static inline uint64_t sad_u8(const uint8_t *a, const uint8_t *b,
			      uint32_t count, uint32_t rounds)
{
	uint64_t sum = 0;

	for (uint32_t repeat = 0; repeat < rounds; repeat++) {
		uint32_t acc = 0;

		for (uint32_t i = 0; i < count; i++) {
			int32_t diff = (int32_t)a[i] - (int32_t)b[i];

			acc += (uint32_t)(diff < 0 ? -diff : diff);
		}
		sum += acc;
	}

	return sum;
}

static inline int64_t dot_s16(const int16_t *a, const int16_t *b,
			      uint32_t count, uint32_t rounds)
{
	int64_t sum = 0;

	for (uint32_t repeat = 0; repeat < rounds; repeat++)
		for (uint32_t i = 0; i < count; i++)
			sum += (int64_t)((int32_t)a[i] * (int32_t)b[i]);

	return sum;
}

static inline int64_t dot_s8(const int8_t *a, const int8_t *b,
			     uint32_t count, uint32_t rounds)
{
	int64_t sum = 0;

	for (uint32_t repeat = 0; repeat < rounds; repeat++) {
		int64_t acc = 0;

		for (uint32_t i = 0; i < count; i++)
			acc += (int32_t)a[i] * (int32_t)b[i];
		sum += acc;
	}

	return sum;
}

#endif
