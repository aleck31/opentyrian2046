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
#include "video_scale.h"

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *const scaling_mode_names[ScalingMode_MAX] = {
	"Center",
	"Integer",
	"Fit 8:5",
	"Fit 4:3",
};

int fullscreen_display;
#if defined(WITH_SDL3_ESP)
ScalingMode scaling_mode = SCALE_CENTER;
#elif defined(IOS) || defined(__3DS__) || defined(PSP)
ScalingMode scaling_mode = SCALE_ASPECT_4_3;
#else
ScalingMode scaling_mode = SCALE_INTEGER;
#endif
static SDL_Rect last_output_rect = { 0, 0, vga_width, vga_height };

SDL_Surface *VGAScreen, *VGAScreenSeg;
SDL_Surface *VGAScreen2;
SDL_Surface *game_screen;

#ifndef WITH_SDL
SDL_Window *main_window = NULL;
static SDL_Renderer *main_window_renderer = NULL;
#endif

#ifdef WITH_SDL3
#if defined(ANDROID) || defined(__ANDROID__)
SDL_PixelFormatDetailsPtr main_window_tex_format = NULL;
#else
const SDL_PixelFormatDetails *main_window_tex_format = NULL;
#endif
#else
SDL_PixelFormat *main_window_tex_format = NULL;
#endif

#ifndef WITH_SDL
static SDL_Texture *main_window_texture = NULL;
#endif

static ScalerFunction scaler_function;
static Uint32 texture_format, texture_rgb_format;
static SDL_Palette *texture_palette;

#ifndef WITH_SDL
static bool texture_linear;

static SDL_Texture *create_output_texture(int width, int height, bool linear)
{
	SDL_Texture *texture = NULL;
	texture_format = texture_rgb_format;
#if defined(WITH_SDL3) && SDL_VERSION_ATLEAST(3, 4, 0)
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

static void upload_canvas(SDL_Surface *surface, SDL_Texture *texture, SDL_Palette *palette)
{
#if defined(WITH_SDL3) && SDL_VERSION_ATLEAST(3, 4, 0)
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
	nn_32(surface, texture);
}

#endif

#ifndef WITH_SDL
static void init_renderer(void);
static void deinit_renderer(void);
static void init_texture(void);
static void deinit_texture(void);

static int window_get_display_index(void);
static void window_center_in_display(int display_index);
static void calc_dst_render_rect(SDL_Surface *src_surface, SDL_Rect *dst_rect);
#ifdef OPENTYRIAN_DEV_HARNESS
static void test_video_transforms(void);
#if defined(WITH_SDL3) && SDL_VERSION_ATLEAST(3, 4, 0)
static void test_palette_upload(void);
#endif
#endif
#endif

#ifndef WITH_SDL
static void scale_and_flip(SDL_Surface *);
#endif

#ifdef WITH_SDL
bool set_scaling_mode_by_name(const char *name)
{
    for (int i = 0; i < ScalingMode_MAX; ++i)
    {
         if (strcmp(name, scaling_mode_names[i]) == 0)
         {
             scaling_mode = i;
             return true;
         }
    }
    return false;
}

void init_video( void )
{
    if (SDL_WasInit(SDL_INIT_VIDEO))
        return;

    if (SDL_InitSubSystem(SDL_INIT_VIDEO) == -1)
    {
        _fprintf(stderr, "error: failed to initialize SDL video: %s\n", SDL_GetError());
        exit(1);
    }

    SDL_WM_SetCaption("OpenTyrian 2000", NULL);

#ifndef WITH_SDL1
    main_window_tex_format = malloc(sizeof(*main_window_tex_format));
    main_window_tex_format->palette=NULL;
    main_window_tex_format->BitsPerPixel=16;
    main_window_tex_format->BytesPerPixel=2;
    main_window_tex_format->Rshift=11;
    main_window_tex_format->Gshift=5;
    main_window_tex_format->Bshift=0;
    main_window_tex_format->Ashift=0;
    main_window_tex_format->Rmask=0x1f<<main_window_tex_format->Rshift;
    main_window_tex_format->Gmask=0x3f<<main_window_tex_format->Gshift;
    main_window_tex_format->Bmask=0x1f<<main_window_tex_format->Bshift;
    main_window_tex_format->Amask=0;
    main_window_tex_format->Rloss=3;
    main_window_tex_format->Gloss=2;
    main_window_tex_format->Bloss=3;
    main_window_tex_format->Aloss=0;
    main_window_tex_format->colorkey=0;
    main_window_tex_format->alpha=0;
#endif

    VGAScreen = VGAScreenSeg = SDL_CreateRGBSurface(SDL_SWSURFACE, vga_width, vga_height, 8, 0, 0, 0, 0);
    VGAScreen2 = SDL_CreateRGBSurface(SDL_SWSURFACE, vga_width, vga_height, 8, 0, 0, 0, 0);
    game_screen = SDL_CreateRGBSurface(SDL_SWSURFACE, vga_width, vga_height, 8, 0, 0, 0, 0);
    
#ifndef WITH_SDL1
    spi_lcd_clear();
#endif

    SDL_FillRect(VGAScreen, NULL, 0);

#ifdef WITH_SDL1
    if (!init_scaler(scaler, false) &&  // try desired scaler and desired fullscreen state
        !init_any_scaler(false) &&      // try any scaler in desired fullscreen state
        !init_any_scaler(!false))       // try any scaler in other fullscreen state
    {
        _fprintf(stderr, "error: failed to initialize any supported video mode\n");
        while(1) SDL_Delay(1);
        exit(EXIT_FAILURE);
    }
#endif
}

int can_init_scaler( unsigned int new_scaler, bool fullscreen )
{
    if (new_scaler >= scalers_count)
        return false;
    
    int w = scalers[new_scaler].width,
        h = scalers[new_scaler].height;
    int flags = SDL_SWSURFACE | SDL_HWPALETTE | (fullscreen ? SDL_FULLSCREEN : 0);

    // test each bitdepth
    for (uint bpp = 32; bpp > 0; bpp -= 8)
    {
        uint temp_bpp = SDL_VideoModeOK(w, h, bpp, flags);
        
        if ((temp_bpp == 32 && scalers[new_scaler].scaler32) ||
            (temp_bpp == 16 && scalers[new_scaler].scaler16))
        {
            return temp_bpp;
        }
        else if (temp_bpp == 24 && scalers[new_scaler].scaler32)
        {
            // scalers don't support 24 bpp because it's a pain
            // so let SDL handle the conversion
            return 32;
        }
    }
    
    return 0;
}

bool init_scaler( unsigned int new_scaler, bool fullscreen )
{
    int w = scalers[new_scaler].width,
        h = scalers[new_scaler].height;
    int bpp = can_init_scaler(new_scaler, fullscreen);
    int flags = SDL_SWSURFACE | SDL_HWPALETTE | (fullscreen ? SDL_FULLSCREEN : 0);
    
    if (bpp == 0)
        return false;
    
    SDL_Surface *const surface = SDL_SetVideoMode(w, h, bpp, flags);
    
    if (surface == NULL)
    {
        _fprintf(stderr, "error: failed to initialize %s video mode %dx%dx%d: %s\n", fullscreen ? "fullscreen" : "windowed", w, h, bpp, SDL_GetError());

        return false;
    }
    
    w = surface->w;
    h = surface->h;
    bpp = surface->format->BitsPerPixel;
    
    printf("initialized video: %dx%dx%d %s\n", w, h, bpp, fullscreen ? "fullscreen" : "windowed");

    scaler = new_scaler;
    main_window_tex_format = malloc(sizeof(*main_window_tex_format));
    memcpy(main_window_tex_format, surface->format, sizeof(*main_window_tex_format));

    switch (bpp)
    {
    case 32:
        scaler_function = scalers[scaler].scaler32;
        break;
    case 16:
        scaler_function = scalers[scaler].scaler16;
        break;
    default:
        scaler_function = NULL;
        break;
    }
    
    if (scaler_function == NULL)
    {
        assert(false);
        return false;
    }

    service_SDL_events(false);
    
    JE_showVGA();
    
    return true;
}

bool can_init_any_scaler( bool fullscreen )
{
    for (int i = scalers_count - 1; i >= 0; --i)
        if (can_init_scaler(i, fullscreen) != 0)
            return true;
    
    return false;
}

bool init_any_scaler( bool fullscreen )
{
    // attempts all scalers from last to first
    for (int i = scalers_count - 1; i >= 0; --i)
        if (init_scaler(i, fullscreen))
            return true;
    
    return false;
}

void deinit_video( void )
{
    SDL_FreeSurface(VGAScreenSeg);
    SDL_FreeSurface(VGAScreen2);
    SDL_FreeSurface(game_screen);

    if (main_window_tex_format)
    {
        free(main_window_tex_format);
    }

    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

void JE_clr256( SDL_Surface * screen)
{
    memset(screen->pixels, 0, screen->pitch * screen->h);
}
void JE_showVGA( void ) { scale_and_flip(VGAScreen); }

void scale_and_flip( SDL_Surface *src_surface )
{
#ifdef WITH_SDL1
    assert(src_surface->format->BitsPerPixel == 8);
    
    SDL_Surface *dst_surface = SDL_GetVideoSurface();
    
    assert(scaler_function != NULL);
    scaler_function(src_surface, dst_surface);

    SDL_Flip(dst_surface);
#else
    SDL_Flip(src_surface);
#endif
}
#else
void init_video(void)
{
#ifndef WITH_SDL3
    if (SDL_WasInit(SDL_INIT_VIDEO) == -1)
        return;

    if (SDL_InitSubSystem(SDL_INIT_VIDEO) == -1)
    {
        _fprintf(stderr, "error: failed to initialize SDL video: %s\n", SDL_GetError());
        exit(1);
    }
#else
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) == false)
    {
        _fprintf(stderr, "error: failed to initialize SDL video: %s\n", SDL_GetError());
        exit(1);
    }

    if (SDL_WasInit(SDL_INIT_VIDEO) == false)
    {
        if (SDL_Init(SDL_INIT_VIDEO) == false) {
            return;
        }
    }
#endif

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

	// Create the window with a temporary initial size, hidden until we set up the
	// scaler and find the true window size
#ifdef WITH_SDL3
#if defined(__PS2__)
    main_window = SDL_CreateWindow(opentyrian_str, 640, 480, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN | SDL_WINDOW_FULLSCREEN);
#elif defined(IOS) || defined(__3DS__)
    main_window = SDL_CreateWindow(opentyrian_str, vga_width, vga_height, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN | SDL_WINDOW_FULLSCREEN);
#else
#ifdef CONFIG_IDF_TARGET
#if CONFIG_BSP_DISPLAY_ROTATION_SWAP_XY
    main_window = SDL_CreateWindow(opentyrian_str, CONFIG_BSP_DISPLAY_HEIGHT, CONFIG_BSP_DISPLAY_WIDTH, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN);
#else
    main_window = SDL_CreateWindow(opentyrian_str, CONFIG_BSP_DISPLAY_WIDTH, CONFIG_BSP_DISPLAY_HEIGHT, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN);
#endif
#else
    main_window = SDL_CreateWindow(opentyrian_str, vga_width, vga_height, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN);
#endif
#endif
#else
#ifdef IOS
    main_window = SDL_CreateWindow(opentyrian_str,
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        vga_width, vga_height, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN | SDL_WINDOW_FULLSCREEN);
#else
    main_window = SDL_CreateWindow(opentyrian_str,
		SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
		vga_width, vga_height, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN);
#endif
#endif

	if (main_window == NULL)
	{
		_fprintf(stderr, "error: failed to create window: %s\n", SDL_GetError());
		exit(EXIT_FAILURE);
	}

	reinit_fullscreen(fullscreen_display);
	init_renderer();
	init_texture();
	init_scaler(scaler);

	SDL_ShowWindow(main_window);

	SDL_SetRenderDrawColor(main_window_renderer, 0, 0, 0, 255);
	SDL_RenderClear(main_window_renderer);
	SDL_RenderPresent(main_window_renderer);
#ifdef OPENTYRIAN_DEV_HARNESS
	if (getenv("OPENTYRIAN_VIDEO_TEST"))
		test_video_transforms();
#if defined(WITH_SDL3) && SDL_VERSION_ATLEAST(3, 4, 0)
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

#ifdef WITH_SDL3
    SDL_DestroySurface(VGAScreenSeg);
    SDL_DestroySurface(VGAScreen2);
    SDL_DestroySurface(game_screen);
#else
	SDL_FreeSurface(VGAScreenSeg);
	SDL_FreeSurface(VGAScreen2);
	SDL_FreeSurface(game_screen);
#endif

	SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

static void init_renderer(void)
{
#ifdef WITH_SDL3
    main_window_renderer = SDL_CreateRenderer(main_window, NULL);
#else
    main_window_renderer = SDL_CreateRenderer(main_window, -1, 0);
#endif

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

#ifdef WITH_SDL1
    int bpp = main_window_tex_format->BitsPerPixel;
#else
#ifdef __PS2__
    int bpp = 16;
#else
	int bpp = 32; // TODOSDL2
#endif
#endif

#ifdef WITH_SDL3
#ifdef __PS2__
    Uint32 format = bpp == 32 ? SDL_PIXELFORMAT_XRGB8888 : SDL_PIXELFORMAT_ABGR1555;
#else
    Uint32 format = bpp == 32 ? SDL_PIXELFORMAT_XRGB8888 : SDL_PIXELFORMAT_RGB565;
#endif
#else
#ifdef __PS2__
    Uint32 format = bpp == 32 ? SDL_PIXELFORMAT_XRGB8888 : SDL_PIXELFORMAT_ABGR1555;
#else
	Uint32 format = bpp == 32 ? SDL_PIXELFORMAT_RGB888 : SDL_PIXELFORMAT_RGB565;
#endif
#endif

	int scaler_w = render_context.ui_width * render_context.scale;
	int scaler_h = render_context.ui_height * render_context.scale;

#ifdef WITH_SDL3
#if defined(ANDROID) || defined(__ANDROID__)
    main_window_tex_format = (SDL_PixelFormatDetailsPtr)SDL_GetPixelFormatDetails(format);
#else
    main_window_tex_format = SDL_GetPixelFormatDetails(format);
#endif
#else
	main_window_tex_format = SDL_AllocFormat(format);
#endif

	texture_rgb_format = format;
	main_window_texture = create_output_texture(scaler_w, scaler_h, false);

	if (main_window_texture == NULL)
	{
		_fprintf(stderr, "error: failed to create scaler texture %dx%dx%s: %s\n", scaler_w, scaler_h, SDL_GetPixelFormatName(format), SDL_GetError());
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

#if defined(WITH_SDL3) && SDL_VERSION_ATLEAST(3, 4, 0)
	SDL_DestroyPalette(texture_palette);
	texture_palette = NULL;
#endif
	if (main_window_tex_format != NULL)
    {
#ifndef WITH_SDL3
		SDL_FreeFormat(main_window_tex_format);
#endif

		main_window_tex_format = NULL;
	}
}

static int window_get_display_index(void)
{
#ifdef WITH_SDL3
    return SDL_GetDisplayForWindow(main_window);
#else
	return SDL_GetWindowDisplayIndex(main_window);
#endif
}

static void window_center_in_display(int display_index)
{
	int win_w, win_h;
	SDL_GetWindowSize(main_window, &win_w, &win_h);

	SDL_Rect bounds;
	SDL_GetDisplayBounds(display_index, &bounds);

	SDL_SetWindowPosition(main_window, bounds.x + (bounds.w - win_w) / 2, bounds.y + (bounds.h - win_h) / 2);
}

static SDL_Point minimum_window_size(unsigned int index)
{
	return (SDL_Point){ MAX(scalers[index].width, render_context.ui_width * render_context.scale),
		MAX(scalers[index].height, render_context.ui_height * render_context.scale) };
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

#ifdef WITH_SDL3
    int num_displays = 0;

    SDL_GetDisplays(&num_displays);

    if (fullscreen_display >= num_displays)
#else
	if (fullscreen_display >= SDL_GetNumVideoDisplays())
#endif
	{
		fullscreen_display = 0;
	}

	SDL_SetWindowFullscreen(main_window, false);
	SDL_Point minimum = minimum_window_size(scaler);
	SDL_SetWindowSize(main_window, minimum.x, minimum.y);

	if (fullscreen_display == -1)
	{
		window_center_in_display(window_get_display_index());
	}
	else
	{
		window_center_in_display(fullscreen_display);

#ifdef WITH_SDL3
        if (SDL_SetWindowFullscreen(main_window, true) == false)
#else
		if (SDL_SetWindowFullscreen(main_window, SDL_WINDOW_FULLSCREEN_DESKTOP) != 0)
#endif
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
	int w, h;
	int scaler_w, scaler_h;

	// Tell video to reinit if the window was manually resized by the user.
	// Also enforce a minimum size on the window.

	SDL_GetWindowSize(main_window, &w, &h);
	SDL_Point minimum = minimum_window_size(scaler);
	scaler_w = minimum.x;
	scaler_h = minimum.y;

	if (w < scaler_w || h < scaler_h)
	{
		w = w < scaler_w ? scaler_w : w;
		h = h < scaler_h ? scaler_h : h;

		SDL_SetWindowSize(main_window, w, h);
	}
}

void toggle_fullscreen(void)
{
	if (fullscreen_display != -1)
		reinit_fullscreen(-1);
	else
#ifdef WITH_SDL3
        reinit_fullscreen(SDL_GetDisplayForWindow(main_window));
#else
		reinit_fullscreen(SDL_GetWindowDisplayIndex(main_window));
#endif
}

bool init_scaler(unsigned int new_scaler)
{
	SDL_Point minimum = minimum_window_size(new_scaler);
	int w = minimum.x, h = minimum.y;
	SDL_SetWindowMinimumSize(main_window, w, h);
#ifdef WITH_SDL3
    int bpp = main_window_tex_format->bits_per_pixel; // TODOSDL2
#else
	int bpp = main_window_tex_format->BitsPerPixel; // TODOSDL2
#endif

	scaler = new_scaler;

	deinit_texture();
	init_texture();

	if (fullscreen_display == -1)
	{
		// Changing scalers, when not in fullscreen mode, forces the window
		// to resize to exactly match the scaler's output dimensions.
		SDL_SetWindowSize(main_window, w, h);
		window_center_in_display(window_get_display_index());
    }

	switch (bpp)
	{
	case 32:
		scaler_function = scalers[scaler].scaler32;
		break;
	case 16:
		scaler_function = scalers[scaler].scaler16;
		break;
	default:
		scaler_function = NULL;
		break;
	}

	if (scaler_function == NULL)
	{
		assert(false);
		return false;
	}

	return true;
}

bool set_scaling_mode_by_name(const char *name)
{
	for (int i = 0; i < ScalingMode_MAX; ++i)
	{
		 if (strcmp(name, scaling_mode_names[i]) == 0)
		 {
			 scaling_mode = i;
			 return true;
		 }
	}
	return false;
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

/* The wide canvas uses whole multiples of its logical size once they reach its physical size: 5x, or 2.5 physical
 * pixels per pixel, fills 1920x1080. Smaller windows fit its aspect with linear filtering, so no texel is dropped. The
 * classic canvas keeps the selected policy (default Integer: whole multiples, centred with bars). */
static bool wide_canvas(void)
{
	return render_context.ui_width == WIDE_UI_WIDTH && render_context.ui_height == WIDE_UI_HEIGHT;
}

static ScalingMode presentation_mode(void)
{
	return wide_canvas() ? SCALE_INTEGER : scaling_mode;
}

static bool presentation_minifies(const SDL_Rect *rect)
{
	return wide_canvas() && (rect->w < render_context.ui_width * render_context.scale || rect->h < render_context.ui_height * render_context.scale);
}

// Fits a canvas of logical size ui_w x ui_h (texture tex_w x tex_h) into the window under `mode`.
static void fit_rect(int ui_w, int ui_h, int tex_w, int tex_h, ScalingMode mode, SDL_Rect *const dst_rect)
{
	int win_w, win_h;
	SDL_GetWindowSize(main_window, &win_w, &win_h);

	int maxh_width, maxw_height;

	switch (mode)
	{
	case SCALE_CENTER:
		dst_rect->w = tex_w;
		dst_rect->h = tex_h;
		break;
	case SCALE_INTEGER:
		dst_rect->w = ui_w;
		dst_rect->h = ui_h;
		while (dst_rect->w + ui_w <= win_w && dst_rect->h + ui_h <= win_h)
		{
			dst_rect->w += ui_w;
			dst_rect->h += ui_h;
		}
		break;
	case SCALE_ASPECT_8_5:
		maxh_width = win_h * (8.f / 5.f);
		maxw_height = win_w * (5.f / 8.f);

		if (maxh_width > win_w)
		{
			dst_rect->w = win_w;
			dst_rect->h = maxw_height;
		}
		else
		{
			dst_rect->w = maxh_width;
			dst_rect->h = win_h;
		}
		break;
	case SCALE_ASPECT_4_3:
		maxh_width = win_h * (4.f / 3.f);
		maxw_height = win_w * (3.f / 4.f);

		if (maxh_width > win_w)
		{
			dst_rect->w = win_w;
			dst_rect->h = maxw_height;
		}
		else
		{
			dst_rect->w = maxh_width;
			dst_rect->h = win_h;
		}
		break;
	case ScalingMode_MAX:
		assert(false);
		break;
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
	if (presentation_mode() != SCALE_INTEGER || presentation_minifies(rect))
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
	float tex_w, tex_h;
	SDL_GetTextureSize(main_window_texture, &tex_w, &tex_h);
	fit_rect(render_context.ui_width, render_context.ui_height, (int)tex_w, (int)tex_h, presentation_mode(), dst_rect);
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
#if defined(WITH_SDL3) && SDL_VERSION_ATLEAST(3, 4, 0)
	SDL_DestroyPalette(texture_palette);
	texture_palette = NULL;
#endif
	main_window_texture = create_output_texture(src_surface->w, src_surface->h, linear);
	if (main_window_texture == NULL)
	{
		_fprintf(stderr, "error: failed to create scaler texture %dx%d: %s\n", src_surface->w, src_surface->h, SDL_GetError());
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

#ifdef WITH_SDL3
	SDL_FRect dst_frect;
#endif

#ifdef WITH_SDL3
    dst_frect.x = (float)dst_rect.x;
    dst_frect.y = (float)dst_rect.y;
    dst_frect.w = (float)dst_rect.w;
    dst_frect.h = (float)dst_rect.h;
#endif

	// Clear the window and blit the output texture to it
	SDL_SetRenderDrawColor(main_window_renderer, 0, 0, 0, 255);
    SDL_RenderClear(main_window_renderer);

#ifdef WITH_SDL3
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
#else
	SDL_RenderCopy(main_window_renderer, main_window_texture, NULL, &dst_rect);
#endif

	SDL_RenderPresent(main_window_renderer);
	diagnostics_end(&present_scope);
	diagnostics_frame_end();

#ifdef WITH_SDL3
    dst_rect.x = (int)dst_frect.x;
    dst_rect.y = (int)dst_frect.y;
    dst_rect.w = (int)dst_frect.w;
    dst_rect.h = (int)dst_frect.h;
#endif

	// Save output rect to be used by mouse functions
	last_output_rect = dst_rect;
}
#endif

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

/** Scales a window distance to classic display units with the gain the classic canvas has in this window, whichever canvas is presented. */
void scaleWindowDistanceToClassic(Sint32 *const inout_x, Sint32 *const inout_y)
{
	SDL_Rect classic;
	fit_rect(CLASSIC_UI_WIDTH, CLASSIC_UI_HEIGHT, CLASSIC_UI_WIDTH * render_context.scale, CLASSIC_UI_HEIGHT * render_context.scale, scaling_mode, &classic);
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
	for (unsigned int i = 0; i < scalers_count; ++i)
	{
		if (!init_scaler(i))
			abort();
		int w, h;
		SDL_Point minimum = minimum_window_size(i);
		reinit_fullscreen(-1);
		SDL_GetWindowSize(main_window, &w, &h);
		if (w < minimum.x || h < minimum.y) abort();
		SDL_SetWindowSize(main_window, 320, 200);
		video_on_win_resize();
		SDL_GetWindowSize(main_window, &w, &h);
		if (w < minimum.x || h < minimum.y) abort();
		nn_32(VGAScreen, main_window_texture);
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
		for (ScalingMode mode = 0; mode < ScalingMode_MAX; ++mode)
		{
			scaling_mode = mode;
			SDL_Rect rect;
			calc_dst_render_rect(VGAScreen, &rect);
			if (rect.x < 0 || rect.y < 0 || rect.x + rect.w > w || rect.y + rect.h > h ||
			    rect.x != (w - rect.w) / 2 || rect.y != (h - rect.h) / 2)
				abort();
			if (mode == SCALE_CENTER && (rect.w != VGAScreen->w || rect.h != VGAScreen->h)) abort();
		}
	}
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
	// The classic canvas under Integer: 5x, centred with 160-pixel pillars and 40-pixel bars, sampled as whole texels.
	scaling_mode = SCALE_INTEGER;
	{
		SDL_Rect rect;
		calc_dst_render_rect(VGAScreen, &rect);
		if (rect.x != 160 || rect.y != 40 || rect.w != 1600 || rect.h != 1000 || presentation_scale_mode(&rect) != whole) abort();
		scaling_mode = SCALE_ASPECT_8_5;
		calc_dst_render_rect(VGAScreen, &rect);
		if (presentation_scale_mode(&rect) != SDL_SCALEMODE_LINEAR) abort();
	}

	// The wide canvas fills 1920x1080 at 2.5 physical pixels per pixel under every policy.
	const int saved_w = render_context.ui_width, saved_h = render_context.ui_height;
	render_context.ui_width = WIDE_UI_WIDTH;
	render_context.ui_height = WIDE_UI_HEIGHT;
	for (ScalingMode mode = 0; mode < ScalingMode_MAX; ++mode)
	{
		scaling_mode = mode;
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
	printf("video gate: 64000 mouse targets, full upload pixels, all policies and %u resize/fullscreen presets pass at %dx%d; in 1920x1080 the classic canvas is 5x with bars and the %dx%d wide canvas fills the window, both sampled %s, and the wide canvas filters below its physical size\n",
	       scalers_count, VGAScreen->w, VGAScreen->h, WIDE_UI_WIDTH, WIDE_UI_HEIGHT, whole == SDL_SCALEMODE_NEAREST ? "nearest" : "pixel-art");
	exit(EXIT_SUCCESS);
}
#include "dev_palette.inc"

#endif

