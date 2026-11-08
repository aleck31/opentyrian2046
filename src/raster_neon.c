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

void raster_filter_row_neon(Uint8 *dst, size_t count, Sint8 col, Sint8 intensity, bool filtration, bool transparency)
{
	raster_filter_row_scalar(dst, count, col, intensity, filtration, transparency);
}

#endif
