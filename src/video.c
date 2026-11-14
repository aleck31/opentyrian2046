#include "diagnostics.h"
/*
 * OpenTyrian: A modern cross-platform port of Tyrian
 * Copyright (C) 2007-2009  The OpenTyrian Development Team
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */
#include "dev_harness.h"
#include "video.h"
#include "display_list.h"
#include "view.h"

#include "keyboard.h"
#include "opentyr.h"
#include "palette.h"

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int fullscreen_display;
static SDL_Rect last_output_rect = { 0, 0, vga_width, vga_height };

SDL_Surface *VGAScreen, *VGAScreenSeg;
SDL_Surface *VGAScreen2;
SDL_Surface *game_screen;

SDL_Window *main_window = NULL;
static SDL_Renderer *main_window_renderer = NULL;

#if defined(ANDROID) || defined(__ANDROID__)
SDL_PixelFormatDetailsPtr main_window_tex_format = NULL;
#else
const SDL_PixelFormatDetails *main_window_tex_format = NULL;
#endif

static SDL_Texture *main_window_texture = NULL;
static Uint32 texture_format, texture_rgb_format;
static SDL_Palette *texture_palette;
static bool texture_linear;

static SDL_Texture *create_output_texture(int width, int height, bool linear)
{
	SDL_Texture *texture = NULL;
	texture_format = texture_rgb_format;
#if SDL_VERSION_ATLEAST(3, 4, 0)
	// Palette shader interpolation rounds differently from RGB hardware filtering.
	bool indexed = !linear, required = false;
	texture_linear = linear;
#ifdef OPENTYRIAN_DEV_HARNESS
	const char *upload = getenv("OPENTYRIAN_TEXTURE_UPLOAD");
	if (upload && strcmp(upload, "auto") && strcmp(upload, "rgb") && strcmp(upload, "indexed")) abort();
	indexed = !linear && (!upload || strcmp(upload, "rgb"));
	required = upload && !strcmp(upload, "indexed");
	if (getenv("OPENTYRIAN_VIDEO_TEST")) indexed = false;
#endif
	const SDL_PixelFormat *formats = SDL_GetPointerProperty(SDL_GetRendererProperties(main_window_renderer), SDL_PROP_RENDERER_TEXTURE_FORMATS_POINTER, NULL);
	bool supported = false;
	if (formats)
		for (; *formats; ++formats) supported |= *formats == SDL_PIXELFORMAT_INDEX8;
	if (indexed && supported)
	{
		texture = SDL_CreateTexture(main_window_renderer, SDL_PIXELFORMAT_INDEX8, SDL_TEXTUREACCESS_STREAMING, width, height);
		texture_palette = SDL_CreatePalette(256);
		if (!texture || !texture_palette || !SDL_SetTexturePalette(texture, texture_palette))
		{
			SDL_DestroyTexture(texture);
			SDL_DestroyPalette(texture_palette);
			texture = NULL;
			texture_palette = NULL;
		}
		else texture_format = SDL_PIXELFORMAT_INDEX8;
	}
	if (required && !texture)
	{
		SDL_Log("Indexed texture required but unavailable: %s", SDL_GetError());
		exit(EXIT_FAILURE);
	}
#endif
	if (!texture) texture = SDL_CreateTexture(main_window_renderer, texture_rgb_format, SDL_TEXTUREACCESS_STREAMING, width, height);
	if (texture) SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
	SDL_Log("Canvas upload: %s (%s)", texture_palette ? "indexed palette" : "RGB", SDL_GetPixelFormatName(texture_format));
	return texture;
}

// Converts the indexed canvas through rgb_palette into a texture of the same size.
static void upload_rgb(SDL_Surface *surface, SDL_Texture *texture)
{
	float texture_w, texture_h;
	SDL_GetTextureSize(texture, &texture_w, &texture_h);
	if ((int)texture_w != surface->w || (int)texture_h != surface->h)
	{
		SDL_Log("Texture upload skipped: %dx%d canvas, %gx%g texture", surface->w, surface->h, texture_w, texture_h);
		return;
	}
	void *pixels;
	int pitch;
	if (!SDL_LockTexture(texture, NULL, &pixels, &pitch))
	{
		SDL_Log("Texture upload skipped: %s", SDL_GetError());
		return;
	}
	for (int y = 0; y < surface->h; ++y)
	{
		const Uint8 *src = (const Uint8 *)surface->pixels + y * surface->pitch;
		Uint32 *dst = (Uint32 *)((Uint8 *)pixels + y * pitch);
		for (int x = 0; x < surface->w; ++x)
			dst[x] = rgb_palette[src[x]];
	}
	SDL_UnlockTexture(texture);
}

static void upload_canvas(SDL_Surface *surface, SDL_Texture *texture, SDL_Palette *palette)
{
#if SDL_VERSION_ATLEAST(3, 4, 0)
	if (palette)
	{
		SDL_Color colors[256];
		memcpy(colors, current_palette(), sizeof(colors));
		for (unsigned i = 0; i < 256; ++i) colors[i].a = 255;
		if (memcmp(colors, palette->colors, sizeof(colors)) && !SDL_SetPaletteColors(palette, colors, 0, 256))
		{
			SDL_Log("Palette upload skipped: %s", SDL_GetError());
			return;
		}
		if (!SDL_UpdateTexture(texture, NULL, surface->pixels, surface->pitch))
			SDL_Log("Indexed upload skipped: %s", SDL_GetError());
		return;
	}
#endif
	upload_rgb(surface, texture);
}

static void init_renderer(void);
static void deinit_renderer(void);
static void init_texture(void);
static void deinit_texture(void);

static int window_get_display_index(void);
static void window_center_in_display(int display_index);
static SDL_Point minimum_window_size(void);
static void calc_dst_render_rect(SDL_Surface *src_surface, SDL_Rect *dst_rect);
static void scale_and_flip(SDL_Surface *);
#ifdef OPENTYRIAN_DEV_HARNESS
static void test_video_transforms(void);
#if SDL_VERSION_ATLEAST(3, 4, 0)
static void test_palette_upload(void);
#endif
#endif

void init_video(void)
{
	if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
	{
		_fprintf(stderr, "error: failed to initialize SDL video: %s\n", SDL_GetError());
		exit(1);
	}

	// Indexed composition dimensions are independent of the window.
	VGAScreen = VGAScreenSeg = render_create_target(render_context.ui_width, render_context.ui_height, render_context.scale);
	VGAScreen2 = render_create_target(render_context.ui_width, render_context.ui_height, render_context.scale);
	game_screen = render_create_target(render_context.ui_width, render_context.ui_height, render_context.scale);
	render_context.display = render_context.present = render_target_ref(VGAScreenSeg);
	render_context.display->retained = true;
	render_context.game = render_target_ref(game_screen);
	render_context.scratch = render_target_ref(VGAScreen2);
	SDL_Log("Indexed canvas %dx%d; logical UI %dx%d", VGAScreen->w, VGAScreen->h, render_context.ui_width, render_context.ui_height);

	// The game code writes to surface->pixels directly without locking, so make sure that we
	// indeed created software surfaces that support this.
	assert(!SDL_MUSTLOCK(VGAScreen));
	assert(!SDL_MUSTLOCK(VGAScreen2));
	assert(!SDL_MUSTLOCK(game_screen));

	JE_clr256(VGAScreen);

	// Hidden until the display mode is applied
	const SDL_Point minimum = minimum_window_size();
	main_window = SDL_CreateWindow(opentyrian_str, minimum.x, minimum.y, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN);
	if (main_window == NULL)
	{
		_fprintf(stderr, "error: failed to create window: %s\n", SDL_GetError());
		exit(EXIT_FAILURE);
	}
	SDL_SetWindowMinimumSize(main_window, minimum.x, minimum.y);

	reinit_fullscreen(fullscreen_display);
	init_renderer();
	init_texture();

	SDL_ShowWindow(main_window);

	SDL_SetRenderDrawColor(main_window_renderer, 0, 0, 0, 255);
	SDL_RenderClear(main_window_renderer);
	SDL_RenderPresent(main_window_renderer);
#ifdef OPENTYRIAN_DEV_HARNESS
	if (getenv("OPENTYRIAN_VIDEO_TEST"))
		test_video_transforms();
#if SDL_VERSION_ATLEAST(3, 4, 0)
	if (getenv("OPENTYRIAN_PALETTE_TEST")) test_palette_upload();
#endif
	int window_w, window_h;
	const char *window = getenv("OPENTYRIAN_WINDOW");
	if (window && sscanf(window, "%dx%d", &window_w, &window_h) == 2)
	{
		SDL_SetWindowMinimumSize(main_window, 1, 1);
		video_harness_window_size(window_w, window_h);
	}
#endif
}

void deinit_video(void)
{
	deinit_texture();
	deinit_renderer();

	SDL_DestroyWindow(main_window);

	SDL_DestroySurface(VGAScreenSeg);
	SDL_DestroySurface(VGAScreen2);
	SDL_DestroySurface(game_screen);

	SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

static void init_renderer(void)
{
	main_window_renderer = SDL_CreateRenderer(main_window, NULL);

	if (main_window_renderer == NULL)
	{
		_fprintf(stderr, "error: failed to create renderer: %s\n", SDL_GetError());
		exit(EXIT_FAILURE);
	}
}

static void deinit_renderer(void)
{
	if (main_window_renderer != NULL)
	{
		SDL_DestroyRenderer(main_window_renderer);
		main_window_renderer = NULL;
	}
}

static void init_texture(void)
{
	assert(main_window_renderer != NULL);

	const Uint32 format = SDL_PIXELFORMAT_XRGB8888;
	const int w = render_context.ui_width * render_context.scale;
	const int h = render_context.ui_height * render_context.scale;

#if defined(ANDROID) || defined(__ANDROID__)
	main_window_tex_format = (SDL_PixelFormatDetailsPtr)SDL_GetPixelFormatDetails(format);
#else
	main_window_tex_format = SDL_GetPixelFormatDetails(format);
#endif

	texture_rgb_format = format;
	main_window_texture = create_output_texture(w, h, false);

	if (main_window_texture == NULL)
	{
		_fprintf(stderr, "error: failed to create canvas texture %dx%dx%s: %s\n", w, h, SDL_GetPixelFormatName(format), SDL_GetError());
		exit(EXIT_FAILURE);
	}
}

static void deinit_texture(void)
{
	if (main_window_texture != NULL)
	{
		SDL_DestroyTexture(main_window_texture);
		main_window_texture = NULL;
	}

#if SDL_VERSION_ATLEAST(3, 4, 0)
	SDL_DestroyPalette(texture_palette);
	texture_palette = NULL;
#endif
	main_window_tex_format = NULL;
}

static int window_get_display_index(void)
{
	return SDL_GetDisplayForWindow(main_window);
}

static void window_center_in_display(int display_index)
{
	int win_w, win_h;
	SDL_GetWindowSize(main_window, &win_w, &win_h);

	SDL_Rect bounds;
	SDL_GetDisplayBounds(display_index, &bounds);

	SDL_SetWindowPosition(main_window, bounds.x + (bounds.w - win_w) / 2, bounds.y + (bounds.h - win_h) / 2);
}

// The wide canvas's physical size: the window opens at it and may not get smaller.
static SDL_Point minimum_window_size(void)
{
	return (SDL_Point){ WIDE_UI_WIDTH * render_context.scale, WIDE_UI_HEIGHT * render_context.scale };
}

static void apply_display_mode(int new_display, bool fallback);

void reinit_fullscreen(int new_display)
{
#if defined(__ANDROID__) || defined(ANDROID)
	// Windows exclude the system bars; the wide canvas needs the whole 1920x1080 panel to present at 2.5x.
	if (new_display < 0)
		new_display = 0;
#endif
	apply_display_mode(new_display, true);
}

// A failed fullscreen request falls back to a window once.
static void apply_display_mode(int new_display, bool fallback)
{
	fullscreen_display = new_display;

	int num_displays = 0;
	SDL_free(SDL_GetDisplays(&num_displays));
	if (fullscreen_display >= num_displays)
		fullscreen_display = 0;

	SDL_SetWindowFullscreen(main_window, false);
	const SDL_Point minimum = minimum_window_size();
	SDL_SetWindowSize(main_window, minimum.x, minimum.y);

	if (fullscreen_display == -1)
	{
		window_center_in_display(window_get_display_index());
	}
	else
	{
		window_center_in_display(fullscreen_display);

		if (!SDL_SetWindowFullscreen(main_window, true))
		{
			SDL_Log("Fullscreen on display %d failed: %s", fullscreen_display, SDL_GetError());
			if (fallback)
				apply_display_mode(-1, false);
			return;
		}
	}
}

void video_on_win_resize(void)
{
	// The platform enforces the minimum size; this catches windows that still get smaller.
	int w, h;
	SDL_GetWindowSize(main_window, &w, &h);
	const SDL_Point minimum = minimum_window_size();
	if (w < minimum.x || h < minimum.y)
		SDL_SetWindowSize(main_window, MAX(w, minimum.x), MAX(h, minimum.y));
}

void toggle_fullscreen(void)
{
	if (fullscreen_display != -1)
		reinit_fullscreen(-1);
	else
		reinit_fullscreen(SDL_GetDisplayForWindow(main_window));
}

void JE_clr256(SDL_Surface *screen)
{
	RenderTarget target = render_target(screen);
	render_fill(screen, target.origin.x, target.origin.y, target.width, target.height, 0);
}

void JE_showVGA(void)
{
	// Presenting while recording means a loop drew outside display_list_suspend().
	assert(!display_list_recording());
	scale_and_flip(view_presented(VGAScreen));
}

/* The canvas uses whole multiples of its logical size once they reach its physical size: 5x, or 2.5 physical pixels
 * per pixel, fills 1920x1080 with the 384x216 wide canvas. Smaller windows fit its aspect with linear filtering, so no
 * texel is dropped. */
static bool presentation_minifies(const SDL_Rect *rect)
{
	return rect->w < render_context.ui_width * render_context.scale || rect->h < render_context.ui_height * render_context.scale;
}

// The largest whole multiple of a ui_w x ui_h canvas that fits the window, centred.
static void integer_rect(int ui_w, int ui_h, SDL_Rect *const dst_rect)
{
	int win_w, win_h;
	SDL_GetWindowSize(main_window, &win_w, &win_h);
	dst_rect->w = ui_w;
	dst_rect->h = ui_h;
	while (dst_rect->w + ui_w <= win_w && dst_rect->h + ui_h <= win_h)
	{
		dst_rect->w += ui_w;
		dst_rect->h += ui_h;
	}
	dst_rect->x = (win_w - dst_rect->w) / 2;
	dst_rect->y = (win_h - dst_rect->h) / 2;
}

/* Integer presentations sample texels with SDL's pixel-art mode where the renderer implements it inside the one
 * textured draw (Metal, OpenGL, Vulkan, GPU): at 2.5 screen pixels per texel it blends the pixel a texel edge crosses
 * instead of alternating 3- and 2-pixel texels, and at whole ratios it equals nearest. SDL's GLES2 renderer, which
 * Android uses, has no such shader, so Android samples nearest. Fit and minified presentations filter linearly. */
static SDL_ScaleMode presentation_scale_mode(const SDL_Rect *rect)
{
	if (presentation_minifies(rect))
		return SDL_SCALEMODE_LINEAR;
#ifdef OPENTYRIAN_DEV_HARNESS
	const char *forced = getenv("OPENTYRIAN_SCALE_MODE");
	if (forced && !strcmp(forced, "nearest"))
		return SDL_SCALEMODE_NEAREST;
#endif
#if SDL_VERSION_ATLEAST(3, 4, 0)
	return SDL_SCALEMODE_PIXELART;
#else
	return SDL_SCALEMODE_NEAREST;
#endif
}

static void calc_dst_render_rect(SDL_Surface *const src_surface, SDL_Rect *const dst_rect)
{
	integer_rect(render_context.ui_width, render_context.ui_height, dst_rect);
	if (presentation_minifies(dst_rect))
	{
		int win_w, win_h;
		SDL_GetWindowSize(main_window, &win_w, &win_h);
		dst_rect->w = MIN(win_w, win_h * render_context.ui_width / render_context.ui_height);
		dst_rect->h = dst_rect->w * render_context.ui_height / render_context.ui_width;
		dst_rect->x = (win_w - dst_rect->w) / 2;
		dst_rect->y = (win_h - dst_rect->h) / 2;
	}
}

static bool texture_lost;

void video_render_device_reset(void)
{
	// A reset device loses every texture; the next presentation creates it again.
	texture_lost = true;
}

// The texture follows the presented canvas: 320x200 classic UI or the 384x216 wide canvas, both at render density.
static void match_texture(SDL_Surface *src_surface, bool linear)
{
	const RenderTarget target = render_target(src_surface);
	if (target.width == render_context.ui_width && target.height == render_context.ui_height && !texture_lost && texture_linear == linear)
		return;
	render_context.ui_width = target.width;
	render_context.ui_height = target.height;
	texture_lost = false;
	SDL_DestroyTexture(main_window_texture);
#if SDL_VERSION_ATLEAST(3, 4, 0)
	SDL_DestroyPalette(texture_palette);
	texture_palette = NULL;
#endif
	main_window_texture = create_output_texture(src_surface->w, src_surface->h, linear);
	if (main_window_texture == NULL)
	{
		_fprintf(stderr, "error: failed to create canvas texture %dx%d: %s\n", src_surface->w, src_surface->h, SDL_GetError());
		exit(EXIT_FAILURE);
	}
	SDL_Log("Presenting %dx%d canvas (logical %dx%d)", src_surface->w, src_surface->h, target.width, target.height);
}

static void scale_and_flip(SDL_Surface *src_surface)
{
#ifdef OPENTYRIAN_DEV_HARNESS
	dev_harness_frame(src_surface);
#endif
	match_texture(src_surface, texture_linear);
	SDL_Rect dst_rect;
	calc_dst_render_rect(src_surface, &dst_rect);
	const SDL_ScaleMode mode = presentation_scale_mode(&dst_rect);
	match_texture(src_surface, mode == SDL_SCALEMODE_LINEAR);
	view_presented_canvas(src_surface);

	{
	DIAGNOSTIC_SCOPE(DIAG_UPLOAD);
	upload_canvas(src_surface, main_window_texture, texture_palette);
	}
	DiagnosticScope present_scope = diagnostics_begin(DIAG_PRESENT);

	// Clear the window and blit the output texture to it
	SDL_SetRenderDrawColor(main_window_renderer, 0, 0, 0, 255);
	SDL_RenderClear(main_window_renderer);

	const SDL_FRect dst_frect = { (float)dst_rect.x, (float)dst_rect.y, (float)dst_rect.w, (float)dst_rect.h };
	SDL_SetTextureScaleMode(main_window_texture, mode);
	SDL_RenderTexture(main_window_renderer, main_window_texture, NULL, &dst_frect);
#ifdef OPENTYRIAN_DEV_HARNESS
	char shot[512];
	if (dev_harness_screenshot(shot, sizeof(shot)))
	{
		SDL_Surface *output = SDL_RenderReadPixels(main_window_renderer, NULL);
		if (!output || !SDL_SaveBMP(output, shot))
		{
			fprintf(stderr, "screenshot %s: %s\n", shot, SDL_GetError());
			exit(EXIT_FAILURE);
		}
		SDL_DestroySurface(output);
	}
#endif

	SDL_RenderPresent(main_window_renderer);
	diagnostics_end(&present_scope);
	diagnostics_frame_end();

	// Save output rect to be used by mouse functions
	last_output_rect = dst_rect;
}

/** Maps a specified point in game screen coordinates to window coordinates. */
void mapScreenPointToWindow(Sint32 *const inout_x, Sint32 *const inout_y)
{
	*inout_x = (2 * *inout_x + 1) * last_output_rect.w / (2 * render_context.ui_width) + last_output_rect.x;
	*inout_y = (2 * *inout_y + 1) * last_output_rect.h / (2 * render_context.ui_height) + last_output_rect.y;
}

/** Maps a specified point in window coordinates to game screen coordinates. */
void mapWindowPointToScreen(Sint32 *const inout_x, Sint32 *const inout_y)
{
	*inout_x = (2 * (*inout_x - last_output_rect.x) + 1) * render_context.ui_width / (2 * last_output_rect.w);
	*inout_y = (2 * (*inout_y - last_output_rect.y) + 1) * render_context.ui_height / (2 * last_output_rect.h);
}

/** Scales a distance in window coordinates to game screen coordinates. */
void scaleWindowDistanceToScreen(Sint32 *const inout_x, Sint32 *const inout_y)
{
	*inout_x = (2 * *inout_x + 1) * render_context.ui_width / (2 * last_output_rect.w);
	*inout_y = (2 * *inout_y + 1) * render_context.ui_height / (2 * last_output_rect.h);
}

/** Scales a window distance to classic display units with the classic steering gain: that of the largest whole multiple of 320x200 that fits the window. */
void scaleWindowDistanceToClassic(Sint32 *const inout_x, Sint32 *const inout_y)
{
	SDL_Rect classic;
	integer_rect(CLASSIC_UI_WIDTH, CLASSIC_UI_HEIGHT, &classic);
	*inout_x = (2 * *inout_x + 1) * CLASSIC_UI_WIDTH / (2 * classic.w);
	*inout_y = (2 * *inout_y + 1) * CLASSIC_UI_HEIGHT / (2 * classic.h);
}

#ifdef OPENTYRIAN_DEV_HARNESS
void video_harness_window_size(int w, int h)
{
	SDL_SetWindowSize(main_window, w, h);
	SDL_SyncWindow(main_window);
	int ww, wh;
	SDL_GetWindowSize(main_window, &ww, &wh);
	if (ww != w || wh != h)
	{
		fprintf(stderr, "harness window is %dx%d, not %dx%d\n", ww, wh, w, h);
		abort();
	}
}

static void test_video_transforms(void)
{
	last_output_rect = (SDL_Rect){ 17, 23, 960, 600 };
	for (int y = 0; y < render_context.ui_height; ++y)
		for (int x = 0; x < render_context.ui_width; ++x)
		{
			Sint32 px = x, py = y;
			mapScreenPointToWindow(&px, &py);
			mapWindowPointToScreen(&px, &py);
			if (px != x || py != y)
				abort();
		}
	for (int color = 0; color < 256; ++color)
		rgb_palette[color] = SDL_MapRGB(main_window_tex_format, NULL, color, 255 - color, (color * 3) & 255);
	for (int y = 0; y < VGAScreen->h; ++y)
		for (int x = 0; x < VGAScreen->w; ++x)
			((Uint8 *)VGAScreen->pixels)[y * VGAScreen->pitch + x] = (x * 17 + y * 29) & 255;
	// Every canvas pixel converts and uploads unchanged.
	upload_rgb(VGAScreen, main_window_texture);
	{
		SDL_FRect output = { 0, 0, VGAScreen->w, VGAScreen->h };
		SDL_Rect region = { 0, 0, VGAScreen->w, VGAScreen->h };
		SDL_SetTextureScaleMode(main_window_texture, SDL_SCALEMODE_NEAREST);
		SDL_RenderTexture(main_window_renderer, main_window_texture, NULL, &output);
		SDL_Surface *readback = SDL_RenderReadPixels(main_window_renderer, &region);
		if (!readback || readback->w != region.w || readback->h != region.h) abort();
		for (int y = 0; y < region.h; ++y)
			for (int x = 0; x < region.w; ++x)
			{
				Uint8 r, g, b, a, expected = ((Uint8 *)VGAScreen->pixels)[y * VGAScreen->pitch + x];
				if (!SDL_ReadSurfacePixel(readback, x, y, &r, &g, &b, &a) ||
				    r != expected || g != 255 - expected || b != ((expected * 3) & 255))
					abort();
			}
		SDL_DestroySurface(readback);
	}

	// Window presets: the canvas's physical size is the windowed default and the minimum.
	const SDL_Point minimum = minimum_window_size();
	if (minimum.x != 768 || minimum.y != 432) abort();
	unsigned int presets = 0;
#if !defined(ANDROID) && !defined(__ANDROID__)
	{
		int w, h;
		// The windowed default, centred
		reinit_fullscreen(-1);
		SDL_SyncWindow(main_window);
		SDL_GetWindowSize(main_window, &w, &h);
		if (fullscreen_display != -1 || w != minimum.x || h != minimum.y)
		{
			fprintf(stderr, "video gate: windowed default is %dx%d on display %d\n", w, h, fullscreen_display);
			abort();
		}
		SDL_Rect rect;
		calc_dst_render_rect(VGAScreen, &rect);
		if (rect.x < 0 || rect.y < 0 || rect.x + rect.w > w || rect.y + rect.h > h ||
		    rect.x != (w - rect.w) / 2 || rect.y != (h - rect.h) / 2 || presentation_minifies(&rect))
			abort();
		++presets;

		// A resize below the minimum
		SDL_SetWindowSize(main_window, 320, 200);
		SDL_SyncWindow(main_window);
		video_on_win_resize();
		SDL_SyncWindow(main_window);
		SDL_GetWindowSize(main_window, &w, &h);
		if (w != minimum.x || h != minimum.y)
		{
			fprintf(stderr, "video gate: a 320x200 resize leaves %dx%d\n", w, h);
			abort();
		}
		++presets;

		// Fullscreen on a missing display uses the first one, or the window if fullscreen fails.
		reinit_fullscreen(99);
		SDL_SyncWindow(main_window);
		const bool fullscreen = SDL_GetWindowFlags(main_window) & SDL_WINDOW_FULLSCREEN;
		SDL_GetWindowSize(main_window, &w, &h);
		if (fullscreen ? fullscreen_display != 0 : (fullscreen_display != -1 || w != minimum.x || h != minimum.y))
		{
			fprintf(stderr, "video gate: fullscreen request gives display %d, %dx%d, fullscreen %d\n", fullscreen_display, w, h, fullscreen);
			abort();
		}
		++presets;

		// Leaving fullscreen restores the windowed default.
		if (fullscreen) toggle_fullscreen();
		SDL_SyncWindow(main_window);
		SDL_GetWindowSize(main_window, &w, &h);
		if (fullscreen_display != -1 || (SDL_GetWindowFlags(main_window) & SDL_WINDOW_FULLSCREEN) || w != minimum.x || h != minimum.y)
		{
			fprintf(stderr, "video gate: leaving fullscreen gives display %d, %dx%d\n", fullscreen_display, w, h);
			abort();
		}
		++presets;
	}
#endif
	// A render device reset recreates the texture at the next presentation.
	SDL_Event reset = { .type = SDL_EVENT_RENDER_DEVICE_RESET };
	if (!SDL_PushEvent(&reset)) abort();
	service_SDL_events(false);
	if (!texture_lost) abort();
	scale_and_flip(VGAScreen);
	if (texture_lost || !main_window_texture) abort();

#if SDL_VERSION_ATLEAST(3, 4, 0)
	const SDL_ScaleMode whole = SDL_SCALEMODE_PIXELART;
#else
	const SDL_ScaleMode whole = SDL_SCALEMODE_NEAREST;
#endif
	SDL_SetWindowSize(main_window, 1920, 1080);
	SDL_SyncWindow(main_window);
	int ww, wh;
	SDL_GetWindowSize(main_window, &ww, &wh);
	if (ww != 1920 || wh != 1080)
	{
		fprintf(stderr, "video gate: window is %dx%d, not 1920x1080\n", ww, wh);
		abort();
	}
	// The classic steering gain is that of 320x200 at 5x, centred with 160-pixel pillars and 40-pixel bars.
	{
		SDL_Rect rect;
		integer_rect(CLASSIC_UI_WIDTH, CLASSIC_UI_HEIGHT, &rect);
		if (rect.x != 160 || rect.y != 40 || rect.w != 1600 || rect.h != 1000) abort();
	}

	// The wide canvas fills 1920x1080 at 2.5 physical pixels per pixel, sampled as whole texels.
	const int saved_w = render_context.ui_width, saved_h = render_context.ui_height;
	render_context.ui_width = WIDE_UI_WIDTH;
	render_context.ui_height = WIDE_UI_HEIGHT;
	{
		SDL_Rect rect;
		calc_dst_render_rect(VGAScreen, &rect);
		if (rect.x || rect.y || rect.w != 1920 || rect.h != 1080 || presentation_minifies(&rect) || presentation_scale_mode(&rect) != whole) abort();
	}
	// Below the canvas's physical size the wide canvas fits the window's aspect and filters instead of dropping texels.
	SDL_SetWindowMinimumSize(main_window, 1, 1);
	SDL_SetWindowSize(main_window, 700, 400);
	SDL_SyncWindow(main_window);
	SDL_GetWindowSize(main_window, &ww, &wh);
	{
		SDL_Rect rect;
		calc_dst_render_rect(VGAScreen, &rect);
		if (ww != 700 || wh != 400 || rect.w != 700 || rect.h != 393 || rect.x != 0 || rect.y != 3 || !presentation_minifies(&rect) ||
		    presentation_scale_mode(&rect) != SDL_SCALEMODE_LINEAR)
		{
			fprintf(stderr, "video gate: %dx%d window presents the wide canvas at %d,%d %dx%d\n", ww, wh, rect.x, rect.y, rect.w, rect.h);
			abort();
		}
	}
	SDL_SetWindowSize(main_window, 1920, 1080);
	SDL_SyncWindow(main_window);
	last_output_rect = (SDL_Rect){ 0, 0, 1920, 1080 };
	for (int y = 0; y < WIDE_UI_HEIGHT; ++y)
		for (int x = 0; x < WIDE_UI_WIDTH; ++x)
		{
			Sint32 px = x, py = y;
			mapScreenPointToWindow(&px, &py);
			mapWindowPointToScreen(&px, &py);
			if (px != x || py != y)
				abort();
		}
	render_context.ui_width = saved_w;
	render_context.ui_height = saved_h;
	printf("video gate: 64000 mouse targets and full upload pixels pass at %dx%d; %u window presets keep the %dx%d minimum (windowed default, a resize below it, fullscreen on a missing display, leaving fullscreen); in 1920x1080 the classic steering gain is 5x and the %dx%d wide canvas fills the window, sampled %s, and filters below its physical size\n",
	       VGAScreen->w, VGAScreen->h, presets, minimum.x, minimum.y, WIDE_UI_WIDTH, WIDE_UI_HEIGHT, whole == SDL_SCALEMODE_NEAREST ? "nearest" : "pixel-art");
	exit(EXIT_SUCCESS);
}
#include "dev_palette.inc"

#endif

