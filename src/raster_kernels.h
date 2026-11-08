#ifndef RASTER_KERNELS_H
#define RASTER_KERNELS_H

#include "render.h"
#include <stddef.h>

// Initialise dispatch on the main thread before rendering or starting workers.
void raster_init(void);
bool raster_has_neon(void);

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

void raster_filter_row(Uint8 *dst, size_t count, Sint8 col, Sint8 intensity, bool filtration, bool transparency);
void raster_filter_row_scalar(Uint8 *dst, size_t count, Sint8 col, Sint8 intensity, bool filtration, bool transparency);
void raster_filter_row_neon(Uint8 *dst, size_t count, Sint8 col, Sint8 intensity, bool filtration, bool transparency);

#endif
