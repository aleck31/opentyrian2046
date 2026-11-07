#include "diagnostics.h"
#include "render.h"
#include "display_list.h"
#include "hd_assets.h"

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

static RenderTarget targets[32], *last_target;
static Uint64 target_generation, image_generation;

struct RenderImageLifetime
{
	unsigned int references;
	Uint64 generation;
	RenderImage released;
};

static void SDLCALL release_target(void *userdata, void *value)
{
	RenderTarget *target = value;
	if (last_target == target) last_target = NULL;
	if (render_context.display == target) render_context.display = NULL;
	if (render_context.game == target) render_context.game = NULL;
	if (render_context.scratch == target) render_context.scratch = NULL;
	*target = (RenderTarget){0};
}

static SDL_Surface *create_target(int width, int height, int scale)
{
	assert(scale == 1 || scale == 2);
	SDL_Surface *surface = SDL_CreateSurface(width * scale, height * scale, SDL_PIXELFORMAT_INDEX8);
	if (!surface)
	{
		fprintf(stderr, "Cannot allocate indexed canvas: %s\n", SDL_GetError());
		exit(EXIT_FAILURE);
	}
	SDL_FillSurfaceRect(surface, NULL, 0);
	assert(surface->pitch % scale == 0);
	for (unsigned int i = 0; i < COUNTOF(targets); ++i)
		if (!targets[i].surface)
		{
			targets[i] = (RenderTarget){ .surface = surface, .pixels = surface->pixels,
				.physical_pitch = surface->pitch, .scale = scale,
				.pitch = surface->pitch / scale, .width = width, .height = height, .generation = ++target_generation };
			if (!SDL_SetPointerPropertyWithCleanup(SDL_GetSurfaceProperties(surface), "tyrian.render_target", &targets[i], release_target, NULL))
				abort();
			return surface;
		}
	fprintf(stderr, "Indexed target registry is full\n");
	abort();
}

SDL_Surface *render_create_surface(int width, int height)
{
	return create_target(width, height, 1);
}

SDL_Surface *render_create_target(int width, int height, int scale)
{
	return create_target(width, height, scale);
}

RenderTarget *render_target_ref(SDL_Surface *surface)
{
	if (!surface) abort();
	if (last_target && last_target->surface == surface)
		return last_target;
	for (unsigned int i = 0; i < COUNTOF(targets); ++i)
		if (targets[i].surface == surface)
			return last_target = &targets[i];
	fprintf(stderr, "Unregistered indexed target\n");
	abort();
}

RenderTarget render_target(SDL_Surface *surface)
{
	return *render_target_ref(surface);
}

static int span_length(RenderTarget target, int offset, int count)
{
	assert(offset >= 0 && offset < target.pitch * target.height);
	int x = offset % target.pitch;
	return MIN(count, target.pitch - x);
}

static void copy_linear(RenderTarget dst, int offset, RenderTarget src, int source, int count)
{
	assert(dst.scale == src.scale);
	count = MIN(count, dst.pitch * dst.height - offset);
	assert(source >= 0 && source + count <= src.pitch * src.height);
	if (dst.surface == src.surface && offset > source && offset < source + count)
	{
		while (count > 0)
		{
			int length = MIN(count, MIN((offset + count - 1) % dst.pitch + 1, (source + count - 1) % src.pitch + 1));
			for (int subrow = 0; subrow < dst.scale; ++subrow)
				memmove(render_pixel(dst, offset + count - length, subrow * dst.scale),
				        render_pixel(src, source + count - length, subrow * src.scale), length * dst.scale);
			count -= length;
		}
		return;
	}
	while (count > 0)
	{
		int length = MIN(span_length(dst, offset, count), span_length(src, source, count));
		for (int subrow = 0; subrow < dst.scale; ++subrow)
			memmove(render_pixel(dst, offset, subrow * dst.scale),
			        render_pixel(src, source, subrow * src.scale), length * dst.scale);
		offset += length;
		source += length;
		count -= length;
	}
}

static void replay_fill(const RenderCommand *command)
{
	render_fill(command->target.surface, command->args[0], command->args[1], command->args[2], command->args[3], command->args[4]);
}

void render_fill(SDL_Surface *surface, int x, int y, int width, int height, Uint8 color)
{
	const int args[] = { x, y, width, height, color };
	if (display_list_record(replay_fill, surface, NULL, args, COUNTOF(args), false)) return;
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	const RenderTarget target = render_target(surface);
	SDL_Rect rect = { (x - target.origin.x) * target.scale, (y - target.origin.y) * target.scale, width * target.scale, height * target.scale };
	SDL_FillSurfaceRect(surface, &rect, color);
}

static void replay_copy(const RenderCommand *command)
{
	render_copy(command->target.surface, command->args[0], command->args[1], command->source.surface, command->args[2], command->args[3], command->args[4], command->args[5]);
}

void render_copy(SDL_Surface *destination, int x, int y, SDL_Surface *source, int sx, int sy, int width, int height)
{
	const int args[] = { x, y, sx, sy, width, height };
	if (display_list_record(replay_copy, destination, source, args, COUNTOF(args), false)) return;
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	RenderTarget dst = render_target(destination), src = render_target(source);
	x -= dst.origin.x; y -= dst.origin.y;
	sx -= src.origin.x; sy -= src.origin.y;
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
			copy_linear(dst, (y + row) * dst.pitch + x, src, (sy + row) * src.pitch + sx, width);
		}
		else
		{
			assert(x >= 0 && x + width <= dst.width && sx >= 0 && sx + width <= src.width);
			assert(y + row >= 0 && y + row < dst.height && sy + row >= 0 && sy + row < src.height);
			Uint8 *d = render_row(dst, y + row, 0) + x * dst.scale;
			const Uint8 *s = render_row(src, sy + row, 0) + sx * src.scale;
			for (int col = 0; col < width; ++col, d += dst.scale, s += src.scale)
				render_store(dst, d, *s);
		}
	}
}

void render_image_init(RenderImage *image, int width, int height, const Uint8 *pixels, const Uint8 *coverage)
{
	image->lifetime = calloc(1, sizeof(*image->lifetime));
	if (!image->lifetime) abort();
	image->lifetime->references = 1;
	image->lifetime->generation = ++image_generation;
	image->generation = image->lifetime->generation;
	image->hd_pixels = image->hd_coverage = NULL;
	image->content_override = false;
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
	if (image->lifetime)
	{
		// Queued draws retain their planes until the bank owner and all commands release them.
		image->lifetime->released = *image;
		render_image_release(image);
	}
	*image = (RenderImage){ 0 };
}

void render_image_retain(RenderImage *destination, const RenderImage *source)
{
	assert(source->lifetime && source->lifetime->references);
	assert(source->generation == source->lifetime->generation);
	*destination = *source;
	++destination->lifetime->references;
}

void render_image_release(RenderImage *image)
{
	if (!image->lifetime) return;
	RenderImageLifetime *lifetime = image->lifetime;
	assert(lifetime->references);
	if (image->generation != lifetime->generation) abort();
	if (--lifetime->references == 0)
	{
		free(lifetime->released.pixels);
		free(lifetime->released.coverage);
		free(lifetime->released.hd_pixels);
		free(lifetime->released.hd_coverage);
		free(lifetime);
	}
	*image = (RenderImage){0};
}

static inline __attribute__((always_inline)) Uint8 apply_effect(Uint8 source, Uint8 destination, RenderEffect effect, Uint8 hue, Sint8 value)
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

static void replay_blit(const RenderCommand *command)
{
	render_blit(command->target.surface, command->args[0], command->args[1], &command->image, command->args[2], command->args[3], command->args[4], command->args[5]);
}

void render_blit(SDL_Surface *surface, int x, int y, const RenderImage *image, RenderEffect effect, Uint8 hue, Sint8 value, bool clip)
{
	const int args[] = { x, y, effect, hue, value, clip };
	RenderCommand *command = display_list_record(replay_blit, surface, NULL, args, COUNTOF(args), false);
	if (command)
	{
		render_image_retain(&command->image, image);
		if (!(image->content_override || (hd_art_enabled && command->target.scale == 2)))
			command->image.hd_pixels = command->image.hd_coverage = NULL;
		command->image.content_override = true;
		return;
	}
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	RenderTarget target = render_target(surface);
	assert(target.scale == 1 || target.scale == 2);
	assert(image->width % 2 == 0 && image->height % 2 == 0);
	x -= target.origin.x; y -= target.origin.y;
	const bool hd = image->hd_pixels && (image->content_override || (hd_art_enabled && target.scale == 2));
	const Uint8 *pixels = hd ? image->hd_pixels : image->pixels;
	const Uint8 *mask = hd ? image->hd_coverage : image->coverage;
	const bool doubled = !hd && target.scale == 2 && (effect == RENDER_COPY || effect == RENDER_HV ||
		effect == RENDER_HV_UNSAFE || effect == RENDER_BLACK || effect == RENDER_FILTER);
	const int source_step = target.scale == 2 && !doubled ? 1 : 2, width = image->width / 2;
	for (int iy = 0; iy < image->height; iy += source_step)
	{
		int dy = y + iy / 2, start = 0, end = width;
		if (clip)
		{
			if (dy < 0 || dy >= target.height)
				continue;
			start = MAX(0, -x);
			end = MIN(width, target.width - x);
		}
		int offset = dy * target.pitch + x + start;
		if (offset < 0) { start -= offset; offset = 0; }
		end = MIN(end, start + target.pitch * target.height - offset);
		while (start < end)
		{
			int length = span_length(target, offset, end - start);
			Uint8 *d = render_pixel(target, offset, target.scale == 2 ? (iy & 1) * 2 : 0);
			const Uint8 *s = pixels + iy * image->width + start * 2;
			const Uint8 *coverage = mask + iy * image->width + start * 2;
			for (int col = 0; col < length; ++col, d += target.scale, s += 2, coverage += 2)
				if (doubled)
				{
					if (*coverage) render_store(target, d, apply_effect(*s, 0, effect, hue, value));
				}
				else
					for (int subpixel = 0; subpixel < target.scale; ++subpixel)
						if (coverage[subpixel])
							d[subpixel] = apply_effect(s[subpixel], d[subpixel], effect, hue, value);
			start += length;
			offset += length;
		}
	}
}

void render_copy_all(SDL_Surface *destination, SDL_Surface *source)
{
	RenderTarget target = render_target(destination);
	RenderTarget src = render_target(source);
	render_copy(destination, target.origin.x, target.origin.y, source, src.origin.x, src.origin.y, target.width, target.height);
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
