#include "menu_frames.h"

#include "hd_assets.h"
#include "hud.h"
#include "pcxmast.h"
#include "render.h"
#include "view.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

typedef enum { MENU_FRAME_MENU, MENU_FRAME_TITLE, MENU_FRAME_PICTURE } MenuFrameStyle;
typedef struct { MenuFrameStyle style; Uint8 palette; const char *name; } MenuFrameVariant;

#include "menu_frames_table.h"

enum { NO_FRAME = -1, NOT_DRAWN = -2 };
// The four pieces of every variant, in canvas units: left and right columns, top and bottom bands.
static const SDL_Rect SIDES[4] = { { 0, 0, 32, 216 }, { 352, 0, 32, 216 }, { 32, 0, 320, 8 }, { 32, 208, 320, 8 } };

static RenderImage pieces[MENU_FRAME_VARIANTS][4];
static bool art_tried, art_loaded;
static int chosen = NO_FRAME, shown = NO_FRAME;
static bool choice_pending;
// One canvas per density; `drawn` is the variant its margins show.
static SDL_Surface *canvases[2];
static int drawn[2] = { NOT_DRAWN, NOT_DRAWN };

static bool art_ready(void)
{
	if (!art_tried)
	{
		art_tried = true;
		HDUiPiece expected[MENU_FRAME_VARIANTS * 4];
		for (unsigned int v = 0; v < MENU_FRAME_VARIANTS; ++v)
			for (unsigned int s = 0; s < 4; ++s)
				expected[v * 4 + s] = (HDUiPiece){ v, s, SIDES[s].w, SIDES[s].h };
		// A missing or rejected file leaves index-0 margins; hd_ui_load logs why, once.
		art_loaded = hd_ui_load("menu2046.hd2", MENU_FRAME_IDENTITY, expected, MENU_FRAME_VARIANTS * 4, &pieces[0][0]);
	}
	return art_loaded;
}

static int variant(MenuFrameStyle style, unsigned int palette)
{
	for (int v = 0; v < MENU_FRAME_VARIANTS; ++v)
		if (menu_frame_variants[v].style == style && menu_frame_variants[v].palette == palette)
			return v;
	return NO_FRAME;
}

static void choose(int v)
{
	chosen = v;
	choice_pending = true;
}

void menu_frames_picture(unsigned int picture)
{
	if (picture < 1 || picture > PCX_NUM)
		return;
	switch (picture)
	{
	case 1: choose(variant(MENU_FRAME_MENU, 0)); break;      // the item screen and its menus
	case 2: choose(variant(MENU_FRAME_TITLE, 7)); break;     // the main menus' background
	case 4: choose(variant(MENU_FRAME_TITLE, 8)); break;     // the title
	case 3: case 6: choose(NO_FRAME); break;                 // gameplay HUD pictures
	default: choose(variant(MENU_FRAME_PICTURE, pcxpal[picture - 1])); break;
	}
}

void menu_frames_cutscene(unsigned int palette)
{
	choose(variant(MENU_FRAME_PICTURE, palette));
}

void menu_frames_clear(void)
{
	choose(NO_FRAME);
}

void menu_frames_palette_upload(void)
{
	if (!choice_pending)
		return;
	shown = chosen;
	choice_pending = false;
}

// The 16:9 canvas is in use when the wide view is selected and its HUD art loaded, as gameplay requires.
static bool framed_view(void)
{
	ViewMode mode = view_setting;
#ifdef OPENTYRIAN_DEV_HARNESS
	const char *forced = getenv("OPENTYRIAN_VIEW");
	if (forced)
		mode = strcmp(forced, "classic") == 0 ? VIEW_CLASSIC : VIEW_WIDE;
#endif
	return mode == VIEW_WIDE && hud_art_ready();
}

SDL_Surface *menu_frames_present(SDL_Surface *screen)
{
	const RenderTarget source = render_target(screen);
	if (source.width != CLASSIC_UI_WIDTH || source.height != CLASSIC_UI_HEIGHT || !framed_view())
		return screen;
	assert(source.scale == 1 || source.scale == 2);
	const int density = source.scale - 1;
	if (!canvases[density])
		canvases[density] = render_create_target(WIDE_UI_WIDTH, WIDE_UI_HEIGHT, source.scale);
	SDL_Surface *canvas = canvases[density];
	const int frame = art_ready() ? shown : NO_FRAME;
	if (drawn[density] != frame)
	{
		render_fill(canvas, 0, 0, WIDE_UI_WIDTH, WIDE_UI_HEIGHT, 0);
		if (frame != NO_FRAME)
			for (unsigned int s = 0; s < 4; ++s)
				render_blit(canvas, SIDES[s].x, SIDES[s].y, &pieces[frame][s], RENDER_COPY, 0, 0, true);
		drawn[density] = frame;
	}
	render_copy(canvas, FRAMED_SCREEN_X, FRAMED_SCREEN_Y, screen, source.origin.x, source.origin.y, CLASSIC_UI_WIDTH, CLASSIC_UI_HEIGHT);
	return canvas;
}

#ifdef OPENTYRIAN_DEV_HARNESS
const char *menu_frames_shown(void)
{
	return shown == NO_FRAME ? NULL : menu_frame_variants[shown].name;
}

bool menu_frames_art(void)
{
	return art_ready();
}
#endif

bool menu_frames_canvas(const SDL_Surface *surface)
{
	return surface && (surface == canvases[0] || surface == canvases[1]);
}
