#include "diagnostics.h"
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

SDL_Surface *render_create_target(int width, int height, int scale)
{
	SDL_Surface *surface = render_create_surface(width * scale, height * scale);
	SDL_SetNumberProperty(SDL_GetSurfaceProperties(surface), "tyrian.render_scale", scale);
	return surface;
}

RenderTarget render_target(SDL_Surface *surface)
{
	const int scale = SDL_GetNumberProperty(SDL_GetSurfaceProperties(surface), "tyrian.render_scale", 1);
	return (RenderTarget){ surface, scale, surface->pitch / scale, surface->w / scale, surface->h / scale };
}

void render_fill(SDL_Surface *surface, int x, int y, int width, int height, Uint8 color)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	const int scale = render_target(surface).scale;
	SDL_Rect rect = { x * scale, y * scale, width * scale, height * scale };
	SDL_FillSurfaceRect(surface, &rect, color);
}

void render_copy(SDL_Surface *destination, int x, int y, SDL_Surface *source, int sx, int sy, int width, int height)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	RenderTarget dst = render_target(destination), src = render_target(source);
	int start = 0, step = 1;
	if (destination == source && y > sy)
	{
		start = height - 1;
		step = -1;
	}
	for (int row = start; row >= 0 && row < height; row += step)
	{
		if (dst.scale == src.scale)
		{
			for (int subrow = 0; subrow < dst.scale; ++subrow)
				memmove(render_pixel(dst, (y + row) * dst.pitch + x, subrow * dst.scale),
				        render_pixel(src, (sy + row) * src.pitch + sx, subrow * src.scale), width * dst.scale);
		}
		else
			for (int col = 0; col < width; ++col)
				for (int plane = 0; plane < dst.scale * dst.scale; ++plane)
					*render_pixel(dst, (y + row) * dst.pitch + x + col, plane) = *render_pixel(src, (sy + row) * src.pitch + sx + col, src.scale == 1 ? 0 : plane);
	}
}

void render_image_init(RenderImage *image, int width, int height, const Uint8 *pixels, const Uint8 *coverage)
{
	image->width = width * 2;
	image->height = height * 2;
	image->pixels = malloc(image->width * image->height);
	image->coverage = malloc(image->width * image->height);
	if (!image->pixels || !image->coverage)
		abort();
	for (int y = 0; y < image->height; ++y)
		for (int x = 0; x < image->width; ++x)
		{
			const int src = (y / 2) * width + x / 2;
			image->pixels[y * image->width + x] = pixels[src];
			image->coverage[y * image->width + x] = coverage[src];
		}
}

void render_image_free(RenderImage *image)
{
	free(image->pixels);
	free(image->coverage);
	*image = (RenderImage){ 0 };
}

static Uint8 apply_effect(Uint8 source, Uint8 destination, RenderEffect effect, Uint8 hue, Sint8 value)
{
	Uint8 brightness = (source & 15) + value;
	if (brightness > 15)
		brightness = brightness >= 31 ? 0 : 15;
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
	}
	abort();
}

void render_blit(SDL_Surface *surface, int x, int y, const RenderImage *image, RenderEffect effect, Uint8 hue, Sint8 value, bool clip)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	RenderTarget target = render_target(surface);
	const int source_step = 2 / target.scale;
	for (int iy = 0; iy < image->height; iy += source_step)
		for (int ix = 0; ix < image->width; ix += source_step)
		{
			const int src = iy * image->width + ix;
			if (!image->coverage[src])
				continue;
			const int dx = x + ix / 2, dy = y + iy / 2;
			if (clip && (dx < 0 || dx >= target.width || dy < 0 || dy >= target.height))
				continue;
			// Unclipped blits retain the classic horizontal row carry.
			const int offset = dy * target.pitch + dx;
			if (offset < 0 || offset >= target.pitch * target.height)
				continue;
			const int plane = (iy % 2) * target.scale + ix % 2;
			Uint8 *destination = render_pixel(target, offset, plane);
			*destination = apply_effect(image->pixels[src], *destination, effect, hue, value);
		}
}

void render_copy_all(SDL_Surface *destination, SDL_Surface *source)
{
	RenderTarget target = render_target(destination);
	render_copy(destination, 0, 0, source, 0, 0, target.width, target.height);
}

static void copy_linear(RenderTarget dst, int offset, RenderTarget src, int source, int count)
{
	for (int i = 0; i < count; ++i)
	{
		if (offset + i >= dst.pitch * dst.height)
			break;
		for (int plane = 0; plane < dst.scale * dst.scale; ++plane)
			*render_pixel(dst, offset + i, plane) = *render_pixel(src, source + i, plane);
	}
}

void render_wipe_step(SDL_Surface *destination, SDL_Surface *previous, SDL_Surface *picture, char kind, int amount)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	RenderTarget dst = render_target(destination), old = render_target(previous), next = render_target(picture);
	for (int y = 0; y < (kind == 'V' ? 199 : 200); ++y)
	{
		if (kind == 'U')
		{
			if (y <= amount)
				render_copy(destination, 0, y, picture, 0, 199 - amount + y, 320, 1);
			else
				render_copy(destination, 0, y, previous, 0, y - amount - 1, 320, 1);
		}
		else if (kind == 'V')
		{
			if (y <= 199 - amount)
				render_copy(destination, 0, y, previous, 0, y, 320, 1);
			else
				render_copy(destination, 0, y, picture, 0, y - (200 - amount), 320, 1);
		}
		else
		{
			// The classic right wipe retains its gap column and horizontal row carry.
			copy_linear(dst, y * dst.pitch, old, y * old.pitch + amount, 319 - amount);
			copy_linear(dst, y * dst.pitch + 320 - amount, next, y * next.pitch, amount + 1);
		}
	}
}
