#ifndef RENDER_H
#define RENDER_H

#include "opentyr.h"

enum { CLASSIC_UI_WIDTH = 320, CLASSIC_UI_HEIGHT = 200 };

typedef struct
{
	int ui_width, ui_height;
	SDL_Rect view;
	SDL_Rect viewport;
	int scale;
	SDL_Surface *display, *game, *scratch;
} RenderContext;

typedef struct
{
	SDL_Surface *surface;
	int scale, pitch, width, height;
} RenderTarget;

typedef struct
{
	int width, height;
	Uint8 *pixels, *coverage;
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
void render_fill(SDL_Surface *surface, int x, int y, int width, int height, Uint8 color);
void render_copy_all(SDL_Surface *destination, SDL_Surface *source);
void render_wipe_step(SDL_Surface *destination, SDL_Surface *previous, SDL_Surface *picture, char kind, int amount);
void render_copy(SDL_Surface *destination, int x, int y, SDL_Surface *source, int sx, int sy, int width, int height);
void render_image_init(RenderImage *image, int width, int height, const Uint8 *pixels, const Uint8 *coverage);
void render_image_free(RenderImage *image);
void render_blit(SDL_Surface *surface, int x, int y, const RenderImage *image, RenderEffect effect, Uint8 hue, Sint8 value, bool clip);

static inline Uint8 *render_pixel(RenderTarget target, int offset, int plane)
{
	return (Uint8 *)target.surface->pixels + ((offset / target.pitch) * target.scale + plane / target.scale) * target.surface->pitch + (offset % target.pitch) * target.scale + plane % target.scale;
}

static inline void render_put(RenderTarget target, int offset, Uint8 color)
{
	Uint8 *pixel = render_pixel(target, offset, 0);
	for (int y = 0; y < target.scale; ++y)
		for (int x = 0; x < target.scale; ++x)
			pixel[y * target.surface->pitch + x] = color;
}

#endif
