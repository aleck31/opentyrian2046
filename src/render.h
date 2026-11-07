#ifndef RENDER_H
#define RENDER_H

#include "opentyr.h"
#include <assert.h>

enum { CLASSIC_UI_WIDTH = 320, CLASSIC_UI_HEIGHT = 200 };

typedef struct
{
	SDL_Surface *surface;
	Uint8 *pixels;
	int physical_pitch, scale, pitch, width, height;
	SDL_Point origin;
	Uint64 generation;
} RenderTarget;

typedef struct RenderImageLifetime RenderImageLifetime;

typedef struct
{
	int ui_width, ui_height;
	SDL_Rect view;
	SDL_Rect viewport;
	int scale;
	RenderTarget *display, *game, *scratch;
} RenderContext;

typedef struct
{
	int width, height;
	Uint8 *pixels, *coverage;
	Uint8 *hd_pixels, *hd_coverage;
	bool content_override;
	RenderImageLifetime *lifetime;
	Uint64 generation;
} RenderImage;

typedef enum
{
	RENDER_COPY, RENDER_BLEND, RENDER_HV_UNSAFE, RENDER_HV,
	RENDER_HV_BLEND, RENDER_DARK, RENDER_BLACK, RENDER_FILTER
} RenderEffect;

extern RenderContext render_context;

SDL_Surface *render_create_surface(int width, int height);
SDL_Surface *render_create_target(int width, int height, int scale);
RenderTarget render_target(SDL_Surface *surface);
RenderTarget *render_target_ref(SDL_Surface *surface);
void render_fill(SDL_Surface *surface, int x, int y, int width, int height, Uint8 color);
void render_copy_all(SDL_Surface *destination, SDL_Surface *source);
void render_wipe_step(SDL_Surface *destination, SDL_Surface *previous, SDL_Surface *picture, char kind, int amount);
void render_copy(SDL_Surface *destination, int x, int y, SDL_Surface *source, int sx, int sy, int width, int height);
void render_image_init(RenderImage *image, int width, int height, const Uint8 *pixels, const Uint8 *coverage);
void render_image_free(RenderImage *image);
void render_image_retain(RenderImage *destination, const RenderImage *source);
void render_image_release(RenderImage *image);
void render_blit(SDL_Surface *surface, int x, int y, const RenderImage *image, RenderEffect effect, Uint8 hue, Sint8 value, bool clip);

static inline __attribute__((always_inline)) Uint8 *render_row(RenderTarget target, int y, int subrow)
{
	return target.pixels + (y * target.scale + subrow) * target.physical_pitch;
}

static inline __attribute__((always_inline)) Uint8 *render_xy(RenderTarget target, int x, int y)
{
	return render_row(target, y - target.origin.y, 0) + (x - target.origin.x) * target.scale;
}

// Linear addresses retain logical row carry; spans resolve them once per row.
static inline __attribute__((always_inline)) Uint8 *render_pixel(RenderTarget target, int offset, int plane)
{
	assert(plane >= 0 && plane < target.scale * target.scale);
	int y = offset / target.pitch, x = offset - y * target.pitch;
	return render_row(target, y, target.scale == 2 ? plane >> 1 : 0) + x * target.scale + (plane & 1);
}

static inline __attribute__((always_inline)) void render_store(RenderTarget target, Uint8 *pixel, Uint8 color)
{
	if (target.scale == 2)
	{
		Uint16 pair = color * 0x101u;
		*(Uint16 *)pixel = pair;
		*(Uint16 *)(pixel + target.physical_pitch) = pair;
	}
	else
		*pixel = color;
}

static inline __attribute__((always_inline)) void render_put(RenderTarget target, int offset, Uint8 color)
{
	render_store(target, render_pixel(target, offset, 0), color);
}

#endif
