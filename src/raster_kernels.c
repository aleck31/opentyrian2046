#include "raster_kernels.h"

#include <stdlib.h>
#include <string.h>

bool raster_neon_compiled(void);

typedef void (*MaskedRow)(Uint8 *, const Uint8 *, const Uint8 *, size_t, RenderEffect, Uint8, Sint8);
typedef void (*NearestRow)(Uint8 *, Uint8 *, const Uint8 *, const Uint8 *, size_t, RenderEffect, Uint8, Sint8);
typedef void (*WaveGroup)(Uint8 *, const Uint8 *, const Uint8 *, const Uint8 *, const Uint8 *, int, bool, Uint8);
typedef void (*InplaceLava)(Uint8 *, const Uint8 *, const Uint8 *, int, int);
typedef void (*PairWave)(Uint8 *, const Uint8 *, const Uint8 *, const Uint8 *, const Uint8 *, bool, Uint8);
typedef void (*InplaceLavaPairs)(Uint8 *, const Uint8 *, const Uint8 *, int);
typedef void (*DarkenRow)(Uint8 *, const Uint8 *, size_t, int, int);
typedef void (*FilterRow)(Uint8 *, size_t, Sint8, Sint8, bool, bool);

static MaskedRow masked_row = raster_masked_row_scalar;
static NearestRow nearest_row = raster_nearest2x_row_scalar;
static WaveGroup wave_group = raster_wave8_scalar;
static InplaceLava inplace_lava = raster_lava_inplace8_scalar;
static PairWave pair_wave = raster_wave_pairs8_scalar;
static InplaceLavaPairs inplace_lava_pairs = raster_lava_inplace_pairs8_scalar;
static DarkenRow darken_row = raster_darken_row_scalar;
static FilterRow filter_row = raster_filter_row_scalar;
static bool initialised, use_neon;

void raster_init(void)
{
	if (initialised) return;
	use_neon = SDL_HasNEON() && raster_neon_compiled();
#ifdef OPENTYRIAN_DEV_HARNESS
	const char *scalar = getenv("OPENTYRIAN_RASTER_SCALAR");
	if (scalar && *scalar && strcmp(scalar, "0")) use_neon = false;
#endif
	if (use_neon)
	{
		masked_row = raster_masked_row_neon;
		nearest_row = raster_nearest2x_row_neon;
		wave_group = raster_wave8_neon;
		inplace_lava = raster_lava_inplace8_neon;
		pair_wave = raster_wave_pairs8_neon;
		inplace_lava_pairs = raster_lava_inplace_pairs8_neon;
		darken_row = raster_darken_row_neon;
		filter_row = raster_filter_row_neon;
	}
	initialised = true;
}

bool raster_has_neon(void)
{
	return use_neon;
}

static inline Uint8 scalar_effect(Uint8 source, Uint8 destination, RenderEffect effect, Uint8 hue, Sint8 value)
{
	Uint8 brightness = (source & 15) + value;
	if (brightness > 15) brightness = brightness >= 31 ? 0 : 15;
	switch (effect)
	{
	case RENDER_COPY: return source;
	case RENDER_BLEND: return (source & 240) | (((source & 15) + (destination & 15)) / 2);
	case RENDER_HV_UNSAFE: return hue | ((source & 15) + value);
	case RENDER_HV: return hue | brightness;
	case RENDER_HV_BLEND: return hue | (((destination & 15) + brightness) / 2);
	case RENDER_DARK: return (destination & 240) | ((destination & 15) / 2);
	case RENDER_BLACK: return 0;
	case RENDER_FILTER: return hue | (source & 15);
	case RENDER_SHADE: return (source & 240) | brightness;
	}
	abort();
}

void raster_masked_row_scalar(Uint8 *dst, const Uint8 *src, const Uint8 *coverage, size_t count, RenderEffect effect, Uint8 hue, Sint8 value)
{
	for (size_t i = 0; i < count; ++i)
		if (coverage[i]) dst[i] = scalar_effect(src[i], dst[i], effect, hue, value);
}

void raster_nearest2x_row_scalar(Uint8 *dst0, Uint8 *dst1, const Uint8 *src, const Uint8 *coverage, size_t count, RenderEffect effect, Uint8 hue, Sint8 value)
{
	for (size_t i = 0; i < count; ++i)
		if (coverage[i * 2])
		{
			const Uint8 color = scalar_effect(src[i * 2], 0, effect, hue, value);
			dst0[i * 2] = dst0[i * 2 + 1] = color;
			dst1[i * 2] = dst1[i * 2 + 1] = color;
		}
}

void raster_wave8_scalar(Uint8 *dst, const Uint8 *original, const Uint8 *shifted, const Uint8 *below, const Uint8 *above, int stride, bool lava, Uint8 water_hue)
{
	assert(stride == 1 || stride == 2);
	for (int i = 7; i >= 0; --i)
	{
		const int x = i * stride;
		if (lava)
		{
			const unsigned int brightness = (shifted[x] & 15) * 2 + (below[x] & 15) + (above ? above[x] & 15 : 0);
			dst[x] = (brightness / 4) | 112;
		}
		else if ((original[x] & 48) == 0) dst[x] = original[x];
		else dst[x] = (((original[x] & 15) + (below[x] & 15)) / 2) | (water_hue << 4);
	}
}

void raster_lava_inplace8_scalar(Uint8 *dst, const Uint8 *below, const Uint8 *above, int stride, int shift)
{
	assert((stride == 1 || stride == 2) && shift >= 1 && shift <= 7);
	for (int i = 7; i >= 0; --i)
	{
		const int x = i * stride;
		const unsigned int brightness = (dst[(i + shift) * stride] & 15) * 2 + (below[x] & 15) + (above ? above[x] & 15 : 0);
		dst[x] = (brightness / 4) | 112;
	}
}

void raster_wave_pairs8_scalar(Uint8 *dst, const Uint8 *original, const Uint8 *shifted, const Uint8 *below, const Uint8 *above, bool lava, Uint8 water_hue)
{
	for (int x = 15; x >= 0; --x)
	{
		if (lava)
		{
			const unsigned int brightness = (shifted[x] & 15) * 2 + (below[x] & 15) + (above ? above[x] & 15 : 0);
			dst[x] = (brightness / 4) | 112;
		}
		else if ((original[x] & 48) == 0) dst[x] = original[x];
		else dst[x] = (((original[x] & 15) + (below[x] & 15)) / 2) | (water_hue << 4);
	}
}

void raster_lava_inplace_pairs8_scalar(Uint8 *dst, const Uint8 *below, const Uint8 *above, int shift)
{
	assert(shift >= 1 && shift <= 7);
	for (int x = 15; x >= 0; --x)
	{
		const unsigned int brightness = (dst[x + shift * 2] & 15) * 2 + (below[x] & 15) + (above ? above[x] & 15 : 0);
		dst[x] = (brightness / 4) | 112;
	}
}

void raster_darken_row_scalar(Uint8 *dst, const Uint8 *above, size_t count, int scale, int phase)
{
	assert(scale == 1 || scale == 2);
	for (size_t column = 0; column < count; ++column, dst += scale)
	{
		// Phase modulo 64 preserves the signed arithmetic shift's low nibble without signed overflow.
		const unsigned int q = (Uint8)((Uint8)phase - (Uint8)column) >> 2;
		for (int subpixel = 0; subpixel < scale; ++subpixel)
		{
			const Uint8 old = dst[subpixel];
			const unsigned int noise = (q + dst[subpixel - 2 * scale] + (above ? above[column * scale + subpixel] : 0)) & 15;
			dst[subpixel] = ((15 * (old & 15) + noise) >> 4) | (old & 240);
		}
	}
}

void raster_filter_row_scalar(Uint8 *dst, size_t count, Sint8 col, Sint8 intensity, bool filtration, bool transparency)
{
	for (size_t i = 0; i < count; ++i)
	{
		if (col != -99 && filtration) dst[i] = ((Uint8)col << 4) | (dst[i] & 15);
		if (intensity != -99 && transparency)
		{
			unsigned int brightness = (dst[i] & 15) + intensity;
			dst[i] = (dst[i] & 240) | (brightness >= 31 ? 0 : MIN(brightness, 15));
		}
	}
}

void raster_masked_row(Uint8 *dst, const Uint8 *src, const Uint8 *coverage, size_t count, RenderEffect effect, Uint8 hue, Sint8 value)
{
	masked_row(dst, src, coverage, count, effect, hue, value);
}

void raster_nearest2x_row(Uint8 *dst0, Uint8 *dst1, const Uint8 *src, const Uint8 *coverage, size_t count, RenderEffect effect, Uint8 hue, Sint8 value)
{
	nearest_row(dst0, dst1, src, coverage, count, effect, hue, value);
}

void raster_wave8(Uint8 *dst, const Uint8 *original, const Uint8 *shifted, const Uint8 *below, const Uint8 *above, int stride, bool lava, Uint8 water_hue)
{
	wave_group(dst, original, shifted, below, above, stride, lava, water_hue);
}

void raster_lava_inplace8(Uint8 *dst, const Uint8 *below, const Uint8 *above, int stride, int shift)
{
	inplace_lava(dst, below, above, stride, shift);
}

void raster_wave_pairs8(Uint8 *dst, const Uint8 *original, const Uint8 *shifted, const Uint8 *below, const Uint8 *above, bool lava, Uint8 water_hue)
{
	pair_wave(dst, original, shifted, below, above, lava, water_hue);
}

void raster_lava_inplace_pairs8(Uint8 *dst, const Uint8 *below, const Uint8 *above, int shift)
{
	inplace_lava_pairs(dst, below, above, shift);
}

void raster_darken_row(Uint8 *dst, const Uint8 *above, size_t count, int scale, int phase)
{
	darken_row(dst, above, count, scale, phase);
}

void raster_filter_row(Uint8 *dst, size_t count, Sint8 col, Sint8 intensity, bool filtration, bool transparency)
{
	filter_row(dst, count, col, intensity, filtration, transparency);
}
