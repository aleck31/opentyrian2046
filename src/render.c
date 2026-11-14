#include "diagnostics.h"
#include "render.h"
#include "raster_kernels.h"
#include "display_list.h"
#include "pack.h"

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

_Thread_local bool render_hidden;
_Thread_local int render_subrow_first, render_subrow_count = 2;
unsigned int render_world_muted;

bool render_world_target_muted(SDL_Surface *surface)
{
	if (!render_world_muted)
		return false;
	const RenderTarget *target = render_target_ref(surface);
	return target == render_context.game || target == render_context.scratch;
}

static RenderTarget targets[32];
static _Thread_local RenderTarget *last_target, *override_a, *override_b;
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
	if (render_context.wide == target) render_context.wide = NULL;
	if (render_context.present == target) render_context.present = NULL;
	*target = (RenderTarget){0};
}

static SDL_Surface *create_target(int width, int height, int scale)
{
	raster_init();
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

void render_override_targets(RenderTarget *a, RenderTarget *b)
{
	override_a = a;
	override_b = b;
}

RenderTarget *render_target_ref(SDL_Surface *surface)
{
	if (!surface) abort();
	if (override_a)
	{
		if (override_a->surface == surface) return override_a;
		if (override_b && override_b->surface == surface) return override_b;
	}
	// Released slots stay in the registry, so a cached slot that now holds another surface simply misses.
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

int render_target_slot(SDL_Surface *surface)
{
	return (int)(render_target_ref(surface) - targets);
}

RenderTarget *render_slot_target(int slot)
{
	assert(slot >= 0 && slot < (int)COUNTOF(targets) && targets[slot].surface);
	return &targets[slot];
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

RenderBox render_span_box(SDL_Surface *surface, int x, int y, int width, int height, bool clip)
{
	const RenderTarget *target = render_target_ref(surface);
	// Unclipped spans past a row end continue on the neighbouring row; camera targets reproduce that carry within the classic frame.
	const int left = target->camera ? 0 : target->origin.x, right = target->camera ? CLASSIC_UI_WIDTH : target->origin.x + target->width;
	if (!clip && (x < left || x + width > right))
		return (RenderBox){ INT16_MIN, MAX(INT16_MIN, y - 1), INT16_MAX, MIN(INT16_MAX, y + height + 1) };
	return (RenderBox){ x, y, x + width, y + height };
}

void render_fill_physical(RenderTarget target, int px, int py, int pw, int ph, Uint8 color)
{
	const int x0 = MAX(0, px), y0 = MAX(0, py);
	const int x1 = MIN(px + pw, target.width * target.scale), y1 = MIN(py + ph, target.height * target.scale);
	for (int y = y0; y < y1; ++y)
		memset(target.pixels + (size_t)y * target.physical_pitch + x0, color, x1 - x0);
}

static void replay_fill(const RenderCommand *command, RenderTarget *target, RenderTarget *source)
{
	const int s = target->scale;
	render_fill_physical(*target, (command->args[0] - target->origin.x) * s, (command->args[1] - target->origin.y) * s,
	                     command->args[2] * s, command->args[3] * s, (Uint8)command->args[4]);
}

void render_fill(SDL_Surface *surface, int x, int y, int width, int height, Uint8 color)
{
	if (render_world_target_muted(surface))
		return;
	const int args[] = { x, y, width, height, color };
	if (display_list_record(RENDER_OP_FILL, replay_fill, surface, NULL, args, COUNTOF(args), false, (RenderBox){ x, y, x + width, y + height })) return;
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	const RenderTarget target = render_target(surface);
	SDL_Rect rect = { (x - target.origin.x) * target.scale, (y - target.origin.y) * target.scale, width * target.scale, height * target.scale };
	SDL_FillSurfaceRect(surface, &rect, color);
}

static void replay_copy(const RenderCommand *command, RenderTarget *target, RenderTarget *source)
{
	render_copy(target->surface, command->args[0], command->args[1], source->surface, command->args[2], command->args[3], command->args[4], command->args[5]);
}

void render_copy(SDL_Surface *destination, int x, int y, SDL_Surface *source, int sx, int sy, int width, int height)
{
	const int args[] = { x, y, sx, sy, width, height };
	if (display_list_record(RENDER_OP_COPY, replay_copy, destination, source, args, COUNTOF(args), false, render_span_box(destination, x, y, width, height, false))) return;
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

void render_image_wrap(RenderImage *image, int width, int height, const Uint8 *planes)
{
	image->lifetime = calloc(1, sizeof(*image->lifetime));
	if (!image->lifetime) abort();
	image->lifetime->references = 1;
	image->lifetime->generation = ++image_generation;
	image->generation = image->lifetime->generation;
	image->hd_pixels = image->hd_coverage = NULL;
	image->authored = false;
	image->width = width;
	image->height = height;
	image->pixels = planes;
	image->coverage = planes + (size_t)width * height;
}

void render_image_init(RenderImage *image, int width, int height, const Uint8 *pixels, const Uint8 *coverage)
{
	const size_t count = (size_t)width * height * 4;
	Uint8 *planes = malloc(2 * count);
	if (!planes)
		abort();
	for (int y = 0; y < 2 * height; ++y)
		for (int x = 0; x < 2 * width; ++x)
		{
			const int src = (y / 2) * width + x / 2;
			planes[y * 2 * width + x] = pixels[src];
			planes[count + y * 2 * width + x] = coverage[src];
		}
	render_image_wrap(image, 2 * width, 2 * height, planes);
}

static Uint8 *mirror_planes(const Uint8 *planes, int width, int height)
{
	const size_t count = (size_t)width * height;
	Uint8 *mirror = malloc(2 * count);
	if (!mirror) abort();
	for (size_t plane = 0; plane < 2; ++plane)
		for (int y = 0; y < height; ++y)
			for (int x = 0; x < width; ++x)
				mirror[plane * count + y * width + x] = planes[plane * count + y * width + width - 1 - x];
	return mirror;
}

void render_image_mirror(RenderImage *image, const RenderImage *source)
{
	*image = *source;
	image->lifetime = calloc(1, sizeof(*image->lifetime));
	if (!image->lifetime) abort();
	image->lifetime->references = 1;
	image->generation = image->lifetime->generation = ++image_generation;
	const size_t count = (size_t)image->width * image->height;
	image->pixels = mirror_planes(source->pixels, image->width, image->height);
	image->coverage = image->pixels + count;
	if (source->hd_pixels)
	{
		image->hd_pixels = mirror_planes(source->hd_pixels, image->width, image->height);
		image->hd_coverage = image->hd_pixels + count;
	}
}

static void release_planes(const Uint8 *planes)
{
	if (!pack_contains(planes))
		free((void *)planes);
}

static void release_lifetime(RenderImageLifetime *lifetime)
{
	assert(lifetime->references);
	if (--lifetime->references == 0)
	{
		release_planes(lifetime->released.pixels);
		// Images without original pixels use their HD planes as both.
		if (lifetime->released.hd_pixels != lifetime->released.pixels)
			release_planes(lifetime->released.hd_pixels);
		free(lifetime);
	}
}

void render_image_free(RenderImage *image)
{
	if (image->lifetime)
	{
		// Queued draws retain their planes until the bank owner and all commands release them.
		if (image->generation != image->lifetime->generation) abort();
		image->lifetime->released = *image;
		release_lifetime(image->lifetime);
	}
	*image = (RenderImage){ 0 };
}

bool render_image_shared(const RenderImage *image)
{
	return image->lifetime && image->lifetime->references > 1;
}

RenderPlanes render_planes_retain(const RenderImage *image, int scale)
{
	assert(image->lifetime && image->lifetime->references);
	assert(image->generation == image->lifetime->generation);
	const bool hd = image->hd_pixels && (image->authored || scale == 2);
	++image->lifetime->references;
	return (RenderPlanes){ hd ? image->hd_pixels : image->pixels, image->lifetime, image->width, image->height, hd };
}

void render_planes_release(RenderPlanes *planes)
{
	if (planes->lifetime)
		release_lifetime(planes->lifetime);
	*planes = (RenderPlanes){ 0 };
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
	case RENDER_SHADE: return (source & 240) | brightness;
	}
	abort();
}

static void replay_blit(const RenderCommand *command, RenderTarget *target, RenderTarget *source)
{
	render_blit_planes(*target, command->blit.x, command->blit.y, &command->blit.planes, command->blit.effect, command->blit.hue, command->blit.value, command->blit.clip);
}

static inline __attribute__((always_inline)) void blit_span(RenderTarget target, Uint8 *d, const Uint8 *s, const Uint8 *coverage, int length, bool doubled, RenderEffect effect, Uint8 hue, Sint8 value)
{
	if (target.scale == 2)
	{
		if (doubled) raster_nearest2x_row(d, d + target.physical_pitch, s, coverage, length, effect, hue, value);
		else raster_masked_row(d, s, coverage, (size_t)length * 2, effect, hue, value);
		return;
	}
	for (int col = 0; col < length; ++col, ++d, s += 2, coverage += 2)
		if (*coverage) *d = apply_effect(*s, *d, effect, hue, value);
}

typedef struct
{
	const Uint8 *pixels, *mask;
	int plane_width, height, width, source_step;
	bool doubled;
} BlitSource;

static BlitSource blit_source(RenderTarget target, const RenderPlanes *planes, RenderEffect effect)
{
	assert(target.scale == 1 || target.scale == 2);
	assert(planes->width % 2 == 0 && planes->height % 2 == 0);
	BlitSource source = { planes->pixels, planes->pixels + (size_t)planes->width * planes->height, planes->width, planes->height, planes->width / 2, 2, false };
	source.doubled = !planes->hd && target.scale == 2 && (effect == RENDER_COPY || effect == RENDER_HV ||
		effect == RENDER_HV_UNSAFE || effect == RENDER_BLACK || effect == RENDER_FILTER || effect == RENDER_SHADE);
	source.source_step = target.scale == 2 && !source.doubled ? 1 : 2;
	return source;
}

// Draws columns [c0, c1) of source row iy at world (x + c0, wy), clipped to the target and to `limit` when given.
static void camera_span(RenderTarget target, BlitSource source, int iy, int x, int wy, int c0, int c1, const SDL_Rect *limit, bool exclude_crop, RenderEffect effect, Uint8 hue, Sint8 value)
{
	int x0 = target.origin.x, x1 = target.origin.x + target.width;
	if (wy < target.origin.y || wy >= target.origin.y + target.height)
		return;
	if (limit)
	{
		if (wy < limit->y || wy >= limit->y + limit->h)
			return;
		x0 = MAX(x0, limit->x);
		x1 = MIN(x1, limit->x + limit->w);
	}
	c0 = MAX(c0, x0 - x);
	c1 = MIN(c1, x1 - x);
	if (c0 >= c1)
		return;
	const SDL_Rect crop = RENDER_CLASSIC_VIEW;
	if (exclude_crop && wy >= crop.y && wy < crop.y + crop.h && x + c0 < crop.x + crop.w && x + c1 > crop.x)
	{
		camera_span(target, source, iy, x, wy, c0, crop.x - x, limit, false, effect, hue, value);
		camera_span(target, source, iy, x, wy, crop.x + crop.w - x, c1, limit, false, effect, hue, value);
		return;
	}
	Uint8 *d = render_row(target, wy - target.origin.y, target.scale == 2 ? iy & 1 : 0) + (x + c0 - target.origin.x) * target.scale;
	const size_t offset = (size_t)iy * source.plane_width + c0 * 2;
	blit_span(target, d, source.pixels + offset, source.mask + offset, c1 - c0, source.doubled, effect, hue, value);
}

// Camera targets keep world positions instead of the classic 320-unit row carry. Classic-visible unclipped draws also
// write the pixels that row carry moved into the classic crop, so that crop matches the classic frame byte for byte.
static void blit_camera(RenderTarget target, int x, int y, BlitSource source, RenderEffect effect, Uint8 hue, Sint8 value, bool clip)
{
	const SDL_Rect crop = RENDER_CLASSIC_VIEW;
	for (int iy = 0; iy < source.height; iy += source.source_step)
	{
		const int wy = y + iy / 2;
		camera_span(target, source, iy, x, wy, 0, source.width, NULL, render_hidden, effect, hue, value);
		if (render_hidden || clip)
			continue;
		if (x < 0)
			camera_span(target, source, iy, x + CLASSIC_UI_WIDTH, wy - 1, 0, MIN(source.width, -x), &crop, false, effect, hue, value);
		if (x + source.width > CLASSIC_UI_WIDTH)
			camera_span(target, source, iy, x - CLASSIC_UI_WIDTH, wy + 1, MAX(0, CLASSIC_UI_WIDTH - x), source.width, &crop, false, effect, hue, value);
	}
}

bool render_point_visible(RenderTarget target, int x, int y)
{
	if (x < target.origin.x || y < target.origin.y || x >= target.origin.x + target.width || y >= target.origin.y + target.height)
		return false;
	const SDL_Rect crop = RENDER_CLASSIC_VIEW;
	return !(render_hidden && target.camera && x >= crop.x && x < crop.x + crop.w && y >= crop.y && y < crop.y + crop.h);
}

void render_blit_planes(RenderTarget target, int x, int y, const RenderPlanes *planes, RenderEffect effect, Uint8 hue, Sint8 value, bool clip)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	const BlitSource source = blit_source(target, planes, effect);
	if (target.camera)
	{
		blit_camera(target, x, y, source, effect, hue, value, clip);
		return;
	}
	x -= target.origin.x; y -= target.origin.y;
	const int width = source.width;
	for (int iy = 0; iy < source.height; iy += source.source_step)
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
			const size_t source_offset = (size_t)iy * source.plane_width + start * 2;
			blit_span(target, d, source.pixels + source_offset, source.mask + source_offset, length, source.doubled, effect, hue, value);
			start += length;
			offset += length;
		}
	}
}

void render_blit_physical(RenderTarget target, int px, int py, const RenderPlanes *planes, RenderEffect effect, Uint8 hue, Sint8 value)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	px -= target.origin.x * target.scale;
	py -= target.origin.y * target.scale;
	const int width = planes->width, height = planes->height, physical_width = target.width * target.scale, physical_height = target.height * target.scale;
	const Uint8 *coverage = planes->pixels + (size_t)width * height;
	const int x0 = MAX(0, -px), x1 = MIN(width, physical_width - px);
	for (int y = MAX(0, -py); y < MIN(height, physical_height - py); ++y)
	{
		Uint8 *d = target.pixels + (size_t)(py + y) * target.physical_pitch + px;
		if (x0 < x1)
			raster_masked_row(d + x0, planes->pixels + (size_t)y * width + x0, coverage + (size_t)y * width + x0, x1 - x0, effect, hue, value);
	}
}

void render_blit(SDL_Surface *surface, int x, int y, const RenderImage *image, RenderEffect effect, Uint8 hue, Sint8 value, bool clip)
{
	if (render_world_target_muted(surface))
		return;
	RenderCommand *command = display_list_record(RENDER_OP_BLIT, replay_blit, surface, NULL, NULL, 0, false, render_span_box(surface, x, y, image->width / 2, image->height / 2, clip));
	if (command)
	{
		command->blit.x = x;
		command->blit.y = y;
		command->blit.effect = effect;
		command->blit.hue = hue;
		command->blit.value = value;
		command->blit.clip = clip;
		command->blit.planes = render_planes_retain(image, render_layer_target(command->layer)->scale);
		return;
	}
	RenderTarget target = render_target(surface);
	const bool hd = image->hd_pixels && (image->authored || target.scale == 2);
	const RenderPlanes planes = { hd ? image->hd_pixels : image->pixels, NULL, image->width, image->height, hd };
	render_blit_planes(target, x, y, &planes, effect, hue, value, clip);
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
