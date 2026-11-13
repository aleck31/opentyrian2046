#ifndef RASTER_KERNELS_H
#define RASTER_KERNELS_H

#include "render.h"
#include <stddef.h>

// Initialise dispatch on the main thread before rendering or starting workers.
void raster_init(void);
bool raster_has_neon(void);

// Blit inputs are stable and do not partially overlap the destination rows.
void raster_masked_row(Uint8 *dst, const Uint8 *src, const Uint8 *coverage, size_t count, RenderEffect effect, Uint8 hue, Sint8 value);
void raster_masked_row_scalar(Uint8 *dst, const Uint8 *src, const Uint8 *coverage, size_t count, RenderEffect effect, Uint8 hue, Sint8 value);
void raster_masked_row_neon(Uint8 *dst, const Uint8 *src, const Uint8 *coverage, size_t count, RenderEffect effect, Uint8 hue, Sint8 value);

// The caller owns both destination rows; source and coverage contain two bytes per logical column.
void raster_nearest2x_row(Uint8 *dst0, Uint8 *dst1, const Uint8 *src, const Uint8 *coverage, size_t count, RenderEffect effect, Uint8 hue, Sint8 value);
void raster_nearest2x_row_scalar(Uint8 *dst0, Uint8 *dst1, const Uint8 *src, const Uint8 *coverage, size_t count, RenderEffect effect, Uint8 hue, Sint8 value);
void raster_nearest2x_row_neon(Uint8 *dst0, Uint8 *dst1, const Uint8 *src, const Uint8 *coverage, size_t count, RenderEffect effect, Uint8 hue, Sint8 value);

// Eight samples at stride 1 or 2; inputs have no intra-group dependency, and the caller owns all 16 bytes at stride 2.
void raster_wave8(Uint8 *dst, const Uint8 *original, const Uint8 *shifted, const Uint8 *below, const Uint8 *above, int stride, bool lava, Uint8 water_hue);
void raster_wave8_scalar(Uint8 *dst, const Uint8 *original, const Uint8 *shifted, const Uint8 *below, const Uint8 *above, int stride, bool lava, Uint8 water_hue);
void raster_wave8_neon(Uint8 *dst, const Uint8 *original, const Uint8 *shifted, const Uint8 *below, const Uint8 *above, int stride, bool lava, Uint8 water_hue);

// Descending in-place lava, shifts 1..7; neighbours are shifted, dst has 8 + shift samples, and stride 2 owns all 16 output bytes.
void raster_lava_inplace8(Uint8 *dst, const Uint8 *below, const Uint8 *above, int stride, int shift);
void raster_lava_inplace8_scalar(Uint8 *dst, const Uint8 *below, const Uint8 *above, int stride, int shift);
void raster_lava_inplace8_neon(Uint8 *dst, const Uint8 *below, const Uint8 *above, int stride, int shift);

// Eight density2 pairs occupy 16 contiguous bytes; the inputs have no intra-group dependency.
void raster_wave_pairs8(Uint8 *dst, const Uint8 *original, const Uint8 *shifted, const Uint8 *below, const Uint8 *above, bool lava, Uint8 water_hue);
void raster_wave_pairs8_scalar(Uint8 *dst, const Uint8 *original, const Uint8 *shifted, const Uint8 *below, const Uint8 *above, bool lava, Uint8 water_hue);
void raster_wave_pairs8_neon(Uint8 *dst, const Uint8 *original, const Uint8 *shifted, const Uint8 *below, const Uint8 *above, bool lava, Uint8 water_hue);

// Descending in-place density2 lava, shifts 1..7; neighbours are shifted and dst has 16 + 2 * shift readable bytes.
void raster_lava_inplace_pairs8(Uint8 *dst, const Uint8 *below, const Uint8 *above, int shift);
void raster_lava_inplace_pairs8_scalar(Uint8 *dst, const Uint8 *below, const Uint8 *above, int shift);
void raster_lava_inplace_pairs8_neon(Uint8 *dst, const Uint8 *below, const Uint8 *above, int shift);

// Left-to-right darkening; dst has a readable processed two-column prefix, and above is a stable count * scale byte span or NULL.
void raster_darken_row(Uint8 *dst, const Uint8 *above, size_t count, int scale, int phase);
void raster_darken_row_scalar(Uint8 *dst, const Uint8 *above, size_t count, int scale, int phase);
void raster_darken_row_neon(Uint8 *dst, const Uint8 *above, size_t count, int scale, int phase);

void raster_filter_row(Uint8 *dst, size_t count, Sint8 col, Sint8 intensity, bool filtration, bool transparency);
void raster_filter_row_scalar(Uint8 *dst, size_t count, Sint8 col, Sint8 intensity, bool filtration, bool transparency);
void raster_filter_row_neon(Uint8 *dst, size_t count, Sint8 col, Sint8 intensity, bool filtration, bool transparency);

#endif
