#include "render.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

RenderContext render_context = {
	.ui_width = CLASSIC_UI_WIDTH,
	.ui_height = CLASSIC_UI_HEIGHT,
	.view = { 24, 0, 264, 184 },
	.viewport = { 0, 0, 264, 184 },
	.scale = 2,
};

SDL_Surface *render_create_surface(int width, int height)
{
	SDL_Surface *surface = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_INDEX8);
	if (!surface)
	{
		fprintf(stderr, "Cannot allocate indexed canvas: %s\n", SDL_GetError());
		exit(EXIT_FAILURE);
	}
	SDL_FillSurfaceRect(surface, NULL, 0);
	return surface;
}

void render_expand(SDL_Surface *destination, const SDL_Surface *source)
{
	const int scale = destination->w / source->w;
	if (destination->w != source->w * scale || destination->h != source->h * scale || scale < 1)
		abort();
	for (int y = 0; y < source->h; ++y)
	{
		const Uint8 *src = (const Uint8 *)source->pixels + y * source->pitch;
		Uint8 *dst = (Uint8 *)destination->pixels + y * scale * destination->pitch;
		for (int x = 0; x < source->w; ++x)
			memset(dst + x * scale, src[x], scale);
		for (int row = 1; row < scale; ++row)
			memcpy(dst + row * destination->pitch, dst, destination->w);
	}
}
