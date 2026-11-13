#include "raster_kernels.h"

#include <stdlib.h>

#if defined(__ARM_NEON) || defined(__aarch64__)
#include <arm_neon.h>

bool raster_neon_compiled(void)
{
	return true;
}

static inline uint8x8_t vector_brightness(uint8x8_t low, Sint8 value)
{
	// Signed negative sums wrap above 31, matching both the byte blit and unsigned filter clamps.
	const uint8x8_t sum = vadd_u8(low, vdup_n_u8((Uint8)value));
	return vand_u8(vmin_u8(sum, vdup_n_u8(15)), vclt_u8(sum, vdup_n_u8(31)));
}

static inline uint8x8_t vector_effect(uint8x8_t source, uint8x8_t destination, RenderEffect effect, Uint8 hue, Sint8 value)
{
	const uint8x8_t low = vand_u8(source, vdup_n_u8(15));
	const uint8x8_t dest_low = vand_u8(destination, vdup_n_u8(15));
	const uint8x8_t hue_vector = vdup_n_u8(hue);
	switch (effect)
	{
	case RENDER_COPY: return source;
	case RENDER_BLEND: return vorr_u8(vand_u8(source, vdup_n_u8(240)), vshr_n_u8(vadd_u8(low, dest_low), 1));
	case RENDER_HV_UNSAFE: return vorr_u8(hue_vector, vadd_u8(low, vdup_n_u8((Uint8)value)));
	case RENDER_HV: return vorr_u8(hue_vector, vector_brightness(low, value));
	case RENDER_HV_BLEND: return vorr_u8(hue_vector, vshr_n_u8(vadd_u8(dest_low, vector_brightness(low, value)), 1));
	case RENDER_DARK: return vorr_u8(vand_u8(destination, vdup_n_u8(240)), vshr_n_u8(dest_low, 1));
	case RENDER_BLACK: return vdup_n_u8(0);
	case RENDER_FILTER: return vorr_u8(hue_vector, low);
	case RENDER_SHADE: return vorr_u8(vand_u8(source, vdup_n_u8(240)), vector_brightness(low, value));
	}
	abort();
}

void raster_masked_row_neon(Uint8 *dst, const Uint8 *src, const Uint8 *coverage, size_t count, RenderEffect effect, Uint8 hue, Sint8 value)
{
	const uint8x8_t zero = vdup_n_u8(0);
	size_t i = 0;
	if (effect == RENDER_COPY)
		for (; count - i >= 16; i += 16)
		{
			const uint8x16_t original = vld1q_u8(dst + i);
			const uint8x16_t covered = vmvnq_u8(vceqq_u8(vld1q_u8(coverage + i), vdupq_n_u8(0)));
			vst1q_u8(dst + i, vbslq_u8(covered, vld1q_u8(src + i), original));
		}
	for (; count - i >= 8; i += 8)
	{
		const uint8x8_t original = vld1_u8(dst + i);
		const uint8x8_t covered = vmvn_u8(vceq_u8(vld1_u8(coverage + i), zero));
		const uint8x8_t result = vector_effect(vld1_u8(src + i), original, effect, hue, value);
		vst1_u8(dst + i, vbsl_u8(covered, result, original));
	}
	raster_masked_row_scalar(dst + i, src + i, coverage + i, count - i, effect, hue, value);
}

void raster_nearest2x_row_neon(Uint8 *dst0, Uint8 *dst1, const Uint8 *src, const Uint8 *coverage, size_t count, RenderEffect effect, Uint8 hue, Sint8 value)
{
	const uint8x8_t zero = vdup_n_u8(0);
	size_t i = 0;
	if (effect == RENDER_COPY)
	{
		for (; count - i >= 8; i += 8)
		{
			const uint8x8_t covered = vmvn_u8(vceq_u8(vld2_u8(coverage + i * 2).val[0], zero));
			const uint8x8_t source = vld2_u8(src + i * 2).val[0];
			const uint8x8x2_t masks = vzip_u8(covered, covered), colors = vzip_u8(source, source);
			const uint8x16_t mask = vcombine_u8(masks.val[0], masks.val[1]);
			const uint8x16_t color = vcombine_u8(colors.val[0], colors.val[1]);
			vst1q_u8(dst0 + i * 2, vbslq_u8(mask, color, vld1q_u8(dst0 + i * 2)));
			vst1q_u8(dst1 + i * 2, vbslq_u8(mask, color, vld1q_u8(dst1 + i * 2)));
		}
		raster_nearest2x_row_scalar(dst0 + i * 2, dst1 + i * 2, src + i * 2, coverage + i * 2, count - i, effect, hue, value);
		return;
	}
	for (; count - i >= 8; i += 8)
	{
		const uint8x8_t covered = vmvn_u8(vceq_u8(vld2_u8(coverage + i * 2).val[0], zero));
		const uint8x8_t result = vector_effect(vld2_u8(src + i * 2).val[0], zero, effect, hue, value);
		const uint8x8x2_t masks = vzip_u8(covered, covered), colors = vzip_u8(result, result);
		for (int half = 0; half < 2; ++half)
		{
			const size_t x = i * 2 + half * 8;
			vst1_u8(dst0 + x, vbsl_u8(masks.val[half], colors.val[half], vld1_u8(dst0 + x)));
			vst1_u8(dst1 + x, vbsl_u8(masks.val[half], colors.val[half], vld1_u8(dst1 + x)));
		}
	}
	raster_nearest2x_row_scalar(dst0 + i * 2, dst1 + i * 2, src + i * 2, coverage + i * 2, count - i, effect, hue, value);
}

static inline uint8x8_t load_wave(const Uint8 *row, int stride)
{
	return stride == 1 ? vld1_u8(row) : vld2_u8(row).val[0];
}

void raster_wave8_neon(Uint8 *dst, const Uint8 *original, const Uint8 *shifted, const Uint8 *below, const Uint8 *above, int stride, bool lava, Uint8 water_hue)
{
	assert(stride == 1 || stride == 2);
	const uint8x8_t nibble = vdup_n_u8(15);
	const uint8x8_t below_low = vand_u8(load_wave(below, stride), nibble);
	uint8x8_t result;
	if (lava)
	{
		const uint8x8_t source_low = vand_u8(load_wave(shifted, stride), nibble);
		const uint8x8_t above_low = above ? vand_u8(load_wave(above, stride), nibble) : vdup_n_u8(0);
		result = vorr_u8(vshr_n_u8(vadd_u8(vadd_u8(source_low, source_low), vadd_u8(below_low, above_low)), 2), vdup_n_u8(112));
	}
	else
	{
		const uint8x8_t source = load_wave(original, stride);
		const uint8x8_t water = vorr_u8(vshr_n_u8(vadd_u8(vand_u8(source, nibble), below_low), 1), vdup_n_u8((Uint8)(water_hue << 4)));
		const uint8x8_t unchanged = vceq_u8(vand_u8(source, vdup_n_u8(48)), vdup_n_u8(0));
		result = vbsl_u8(unchanged, source, water);
	}
	if (stride == 1) vst1_u8(dst, result);
	else
	{
		uint8x8x2_t pair = vld2_u8(dst);
		pair.val[0] = result;
		vst2_u8(dst, pair);
	}
}

void raster_lava_inplace8_neon(Uint8 *dst, const Uint8 *below, const Uint8 *above, int stride, int shift)
{
	assert((stride == 1 || stride == 2) && shift >= 1 && shift <= 7);
	const uint8x8_t nibble = vdup_n_u8(15);
	const uint8x8_t initial = vand_u8(load_wave(dst + shift * stride, stride), nibble);
	const uint8x8_t above_low = above ? vand_u8(load_wave(above, stride), nibble) : vdup_n_u8(0);
	const uint8x8_t half = vhadd_u8(vand_u8(load_wave(below, stride), nibble), above_low);
	uint8x8_t output = vhadd_u8(initial, half);
	// Each stage propagates the descending recurrence by shift lanes; two halving adds equal the lava division.
#define LAVA_CASE(distance, stages) \
	case distance: { \
		const uint8x8_t tail = vext_u8(initial, initial, 8 - distance); \
		for (int stage = 1; stage < stages; ++stage) output = vhadd_u8(vext_u8(output, tail, distance), half); \
		break; \
	}
	switch (shift)
	{
	LAVA_CASE(1, 8)
	LAVA_CASE(2, 4)
	LAVA_CASE(3, 3)
	LAVA_CASE(4, 2)
	LAVA_CASE(5, 2)
	LAVA_CASE(6, 2)
	LAVA_CASE(7, 2)
	default: abort();
	}
#undef LAVA_CASE
	output = vorr_u8(output, vdup_n_u8(112));
	if (stride == 1) vst1_u8(dst, output);
	else
	{
		uint8x8x2_t pair = vld2_u8(dst);
		pair.val[0] = output;
		vst2_u8(dst, pair);
	}
}

void raster_wave_pairs8_neon(Uint8 *dst, const Uint8 *original, const Uint8 *shifted, const Uint8 *below, const Uint8 *above, bool lava, Uint8 water_hue)
{
	const uint8x16_t nibble = vdupq_n_u8(15);
	const uint8x16_t below_low = vandq_u8(vld1q_u8(below), nibble);
	uint8x16_t result;
	if (lava)
	{
		const uint8x16_t source_low = vandq_u8(vld1q_u8(shifted), nibble);
		const uint8x16_t above_low = above ? vandq_u8(vld1q_u8(above), nibble) : vdupq_n_u8(0);
		result = vorrq_u8(vhaddq_u8(source_low, vhaddq_u8(below_low, above_low)), vdupq_n_u8(112));
	}
	else
	{
		const uint8x16_t source = vld1q_u8(original);
		const uint8x16_t water = vorrq_u8(vhaddq_u8(vandq_u8(source, nibble), below_low), vdupq_n_u8((Uint8)(water_hue << 4)));
		const uint8x16_t unchanged = vceqq_u8(vandq_u8(source, vdupq_n_u8(48)), vdupq_n_u8(0));
		result = vbslq_u8(unchanged, source, water);
	}
	vst1q_u8(dst, result);
}

void raster_lava_inplace_pairs8_neon(Uint8 *dst, const Uint8 *below, const Uint8 *above, int shift)
{
	assert(shift >= 1 && shift <= 7);
	const uint8x16_t nibble = vdupq_n_u8(15);
	const uint8x16_t initial = vandq_u8(vld1q_u8(dst + shift * 2), nibble);
	const uint8x16_t above_low = above ? vandq_u8(vld1q_u8(above), nibble) : vdupq_n_u8(0);
	const uint8x16_t half = vhaddq_u8(vandq_u8(vld1q_u8(below), nibble), above_low);
	uint8x16_t output = vhaddq_u8(initial, half);
	// Even byte shifts retain the independent horizontal planes while propagating their descending recurrence.
#define LAVA_PAIR_CASE(distance, stages) \
	case distance: { \
		const uint8x16_t tail = vextq_u8(initial, initial, 16 - distance * 2); \
		for (int stage = 1; stage < stages; ++stage) output = vhaddq_u8(vextq_u8(output, tail, distance * 2), half); \
		break; \
	}
	switch (shift)
	{
	LAVA_PAIR_CASE(1, 8)
	LAVA_PAIR_CASE(2, 4)
	LAVA_PAIR_CASE(3, 3)
	LAVA_PAIR_CASE(4, 2)
	LAVA_PAIR_CASE(5, 2)
	LAVA_PAIR_CASE(6, 2)
	LAVA_PAIR_CASE(7, 2)
	default: abort();
	}
#undef LAVA_PAIR_CASE
	vst1q_u8(dst, vorrq_u8(output, vdupq_n_u8(112)));
}

static inline uint8x8_t darken_stage(uint8x8_t low, uint8x8_t base, uint8x8_t left)
{
	const uint8x8_t noise = vand_u8(vadd_u8(base, left), vdup_n_u8(15));
	return vadd_u8(low, vclt_u8(noise, low));
}

static inline uint8x16_t darken_pair_stage(uint8x16_t low, uint8x16_t base, uint8x16_t left)
{
	const uint8x16_t noise = vandq_u8(vaddq_u8(base, left), vdupq_n_u8(15));
	return vaddq_u8(low, vcltq_u8(noise, low));
}

void raster_darken_row_neon(Uint8 *dst, const Uint8 *above, size_t count, int scale, int phase)
{
	assert(scale == 1 || scale == 2);
	size_t column = 0;
	if (scale == 1)
	{
		const uint8x8_t offsets = { 0, 1, 2, 3, 4, 5, 6, 7 };
		for (; count - column >= 8; column += 8)
		{
			Uint8 *pixel = dst + column;
			const uint8x8_t old = vld1_u8(pixel), low = vand_u8(old, vdup_n_u8(15));
			const uint8x8_t left = vld1_u8(pixel - 2), prefix = vext_u8(left, left, 2);
			const uint8x8_t q = vshr_n_u8(vsub_u8(vdup_n_u8((Uint8)((Uint8)phase - (Uint8)column)), offsets), 2);
			const uint8x8_t base = vadd_u8(q, above ? vld1_u8(above + column) : vdup_n_u8(0));
			uint8x8_t output = darken_stage(low, base, left);
			// Each stage resolves two more logical columns while retaining the original brightness.
			output = darken_stage(low, base, vext_u8(prefix, output, 6));
			output = darken_stage(low, base, vext_u8(prefix, output, 6));
			output = darken_stage(low, base, vext_u8(prefix, output, 6));
			vst1_u8(pixel, vorr_u8(vand_u8(old, vdup_n_u8(240)), output));
		}
	}
	else
	{
		const uint8x16_t offsets = { 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7 };
		for (; count - column >= 8; column += 8)
		{
			Uint8 *pixel = dst + column * 2;
			const uint8x16_t old = vld1q_u8(pixel), low = vandq_u8(old, vdupq_n_u8(15));
			const uint8x16_t left = vld1q_u8(pixel - 4), prefix = vextq_u8(left, left, 4);
			const uint8x16_t q = vshrq_n_u8(vsubq_u8(vdupq_n_u8((Uint8)((Uint8)phase - (Uint8)column)), offsets), 2);
			const uint8x16_t base = vaddq_u8(q, above ? vld1q_u8(above + column * 2) : vdupq_n_u8(0));
			uint8x16_t output = darken_pair_stage(low, base, left);
			output = darken_pair_stage(low, base, vextq_u8(prefix, output, 12));
			output = darken_pair_stage(low, base, vextq_u8(prefix, output, 12));
			output = darken_pair_stage(low, base, vextq_u8(prefix, output, 12));
			vst1q_u8(pixel, vorrq_u8(vandq_u8(old, vdupq_n_u8(240)), output));
		}
	}
	raster_darken_row_scalar(dst + column * scale, above ? above + column * scale : NULL, count - column, scale, (Uint8)((Uint8)phase - (Uint8)column));
}

void raster_filter_row_neon(Uint8 *dst, size_t count, Sint8 col, Sint8 intensity, bool filtration, bool transparency)
{
	const bool set_hue = col != -99 && filtration, set_brightness = intensity != -99 && transparency;
	if (!set_hue && !set_brightness) return;
	const uint8x8_t nibble = vdup_n_u8(15), hue = vdup_n_u8((Uint8)((Uint8)col << 4));
	size_t i = 0;
	for (; count - i >= 8; i += 8)
	{
		uint8x8_t color = vld1_u8(dst + i);
		const uint8x8_t low = vand_u8(color, nibble);
		if (set_hue) color = vorr_u8(hue, low);
		if (set_brightness) color = vorr_u8(vand_u8(color, vdup_n_u8(240)), vector_brightness(low, intensity));
		vst1_u8(dst + i, color);
	}
	raster_filter_row_scalar(dst + i, count - i, col, intensity, filtration, transparency);
}

#else

bool raster_neon_compiled(void)
{
	return false;
}

void raster_masked_row_neon(Uint8 *dst, const Uint8 *src, const Uint8 *coverage, size_t count, RenderEffect effect, Uint8 hue, Sint8 value)
{
	raster_masked_row_scalar(dst, src, coverage, count, effect, hue, value);
}

void raster_nearest2x_row_neon(Uint8 *dst0, Uint8 *dst1, const Uint8 *src, const Uint8 *coverage, size_t count, RenderEffect effect, Uint8 hue, Sint8 value)
{
	raster_nearest2x_row_scalar(dst0, dst1, src, coverage, count, effect, hue, value);
}

void raster_wave8_neon(Uint8 *dst, const Uint8 *original, const Uint8 *shifted, const Uint8 *below, const Uint8 *above, int stride, bool lava, Uint8 water_hue)
{
	raster_wave8_scalar(dst, original, shifted, below, above, stride, lava, water_hue);
}

void raster_lava_inplace8_neon(Uint8 *dst, const Uint8 *below, const Uint8 *above, int stride, int shift)
{
	raster_lava_inplace8_scalar(dst, below, above, stride, shift);
}

void raster_wave_pairs8_neon(Uint8 *dst, const Uint8 *original, const Uint8 *shifted, const Uint8 *below, const Uint8 *above, bool lava, Uint8 water_hue)
{
	raster_wave_pairs8_scalar(dst, original, shifted, below, above, lava, water_hue);
}

void raster_lava_inplace_pairs8_neon(Uint8 *dst, const Uint8 *below, const Uint8 *above, int shift)
{
	raster_lava_inplace_pairs8_scalar(dst, below, above, shift);
}

void raster_darken_row_neon(Uint8 *dst, const Uint8 *above, size_t count, int scale, int phase)
{
	raster_darken_row_scalar(dst, above, count, scale, phase);
}

void raster_filter_row_neon(Uint8 *dst, size_t count, Sint8 col, Sint8 intensity, bool filtration, bool transparency)
{
	raster_filter_row_scalar(dst, count, col, intensity, filtration, transparency);
}

#endif
