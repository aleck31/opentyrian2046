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
	// World surfaces of a wide camera: blits clip, keep hidden draws out of the classic crop and reproduce classic row carry inside it.
	bool camera;
	// Display surfaces whose HUD patches the display list retains.
	bool retained;
} RenderTarget;

typedef struct RenderImageLifetime RenderImageLifetime;

// World units are the classic 320x200 playfield frame; the camera maps world to display as viewport + (world - view).
typedef struct
{
	int ui_width, ui_height;
	SDL_Rect view;
	SDL_Rect viewport;
	int scale;
	// game/scratch are the camera's world surfaces; present is the display the camera copies into.
	RenderTarget *display, *game, *scratch, *wide, *present;
} RenderContext;

// The classic camera, which every wide frame contains unchanged.
static const SDL_Rect RENDER_CLASSIC_VIEW = { 24, 0, 264, 184 };

/* Planes are physical 2x images; each coverage plane directly follows its indices and never changes. Classic planes are
 * the original's pixels at 2x; HD planes, when present, draw on density-2 targets, and on every target when authored.
 * Planes inside the resource pack's read-only mapping are borrowed; the others are heap allocations the image owns. */
typedef struct
{
	int width, height;
	const Uint8 *pixels, *coverage;
	const Uint8 *hd_pixels, *hd_coverage;
	bool authored;
	RenderImageLifetime *lifetime;
	Uint64 generation;
} RenderImage;

// The planes one draw selected, pinned by a lifetime reference while queued.
typedef struct
{
	const Uint8 *pixels;
	RenderImageLifetime *lifetime;
	Uint16 width, height;
	bool hd;
} RenderPlanes;

typedef enum
{
	RENDER_COPY, RENDER_BLEND, RENDER_HV_UNSAFE, RENDER_HV,
	RENDER_HV_BLEND, RENDER_DARK, RENDER_BLACK, RENDER_FILTER,
	// The source's own hue with its brightness moved by `value`, clamped to 0..15.
	RENDER_SHADE
} RenderEffect;

extern RenderContext render_context;
// Set while drawing commands the classic camera skips; each composition thread has its own.
extern _Thread_local bool render_hidden;
// Nonzero while a camera hides a classic overlay: blits and fills on the camera's world surfaces draw and record nothing.
extern unsigned int render_world_muted;
bool render_world_target_muted(SDL_Surface *surface);

SDL_Surface *render_create_surface(int width, int height);
SDL_Surface *render_create_target(int width, int height, int scale);
RenderTarget render_target(SDL_Surface *surface);
RenderTarget *render_target_ref(SDL_Surface *surface);
int render_target_slot(SDL_Surface *surface);
RenderTarget *render_slot_target(int slot);
void render_fill(SDL_Surface *surface, int x, int y, int width, int height, Uint8 color);
void render_copy_all(SDL_Surface *destination, SDL_Surface *source);
void render_wipe_step(SDL_Surface *destination, SDL_Surface *previous, SDL_Surface *picture, char kind, int amount);
void render_copy(SDL_Surface *destination, int x, int y, SDL_Surface *source, int sx, int sy, int width, int height);
// Logical planes expanded to 2x on the heap.
void render_image_init(RenderImage *image, int width, int height, const Uint8 *pixels, const Uint8 *coverage);
// An image over existing physical planes (width x height indices, then coverage): borrowed from the pack, else owned.
void render_image_wrap(RenderImage *image, int width, int height, const Uint8 *planes);
void render_image_free(RenderImage *image);
// A horizontally reversed copy with its own lifetime.
void render_image_mirror(RenderImage *image, const RenderImage *source);
// Whether queued draws still reference the image's planes.
bool render_image_shared(const RenderImage *image);
// Selects the planes a draw at `scale` uses and pins them.
RenderPlanes render_planes_retain(const RenderImage *image, int scale);
void render_planes_release(RenderPlanes *planes);
void render_blit(SDL_Surface *surface, int x, int y, const RenderImage *image, RenderEffect effect, Uint8 hue, Sint8 value, bool clip);
// Draws planes 1:1 at physical pixel (px, py); HUD layouts place art at half units.
void render_blit_physical(RenderTarget target, int px, int py, const RenderPlanes *planes, RenderEffect effect, Uint8 hue, Sint8 value);
void render_blit_planes(RenderTarget target, int x, int y, const RenderPlanes *planes, RenderEffect effect, Uint8 hue, Sint8 value, bool clip);
// Whether a pixel draw at world (x, y) lands on the target under the camera rules.
bool render_point_visible(RenderTarget target, int x, int y);
/* Effects that are recurrences over a subpixel plane (the wave, darkening) compute only the planes of the subpixel rows
 * this composition thread owns: [render_subrow_first, render_subrow_first + render_subrow_count). */
extern _Thread_local int render_subrow_first, render_subrow_count;

static inline bool render_plane_selected(int plane, int scale)
{
	const int subrow = scale == 2 ? plane >> 1 : 0;
	return subrow >= render_subrow_first && subrow < render_subrow_first + render_subrow_count;
}

// Fills physical rectangle (px, py, pw, ph) relative to the target's origin, clipped to the target.
void render_fill_physical(RenderTarget target, int px, int py, int pw, int ph, Uint8 color);
/* While composing a band, a thread resolves the command's surfaces to band views: lookups of `a` (and `b`, if given)
 * return those views instead of the registered targets. NULL clears both. */
void render_override_targets(RenderTarget *a, RenderTarget *b);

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
