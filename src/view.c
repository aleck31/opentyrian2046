#include "view.h"

#include "display_list.h"
#include "hud.h"
#include "menu_frames.h"
#include "video.h"

#include <assert.h>

SDL_Surface *wide_display;

// The wide world covers the camera with room for the wave filter's reach and the flip smoothie's lower rows.
static const SDL_Rect WIDE_WORLD = { -12, -32, 344, 248 };
// Classic playfield coordinate (0, 0) on the wide display.
static const SDL_Point OVERLAY_ORIGIN = { -(32 + 24 + 4), -28 };

// Menus and other classic screens draw on the 320x200 world surfaces; gameplay uses the wide ones.
static SDL_Surface *menu_world, *menu_world2, *wide_world, *wide_world2, *wide_scratch;
static SDL_Surface *saved_seg, *saved_screen, *saved_screen2;
static bool gameplay, origin_override;
static SDL_Point classic_origin_override;
static SDL_Surface *presented_canvas;
static unsigned int overlay_depth;

static SDL_Surface *create(SDL_Rect rect, bool camera, bool retained)
{
	SDL_Surface *surface = render_create_target(rect.w, rect.h, render_context.scale);
	RenderTarget *target = render_target_ref(surface);
	target->origin = (SDL_Point){ rect.x, rect.y };
	target->camera = camera;
	target->retained = retained;
	return surface;
}

void view_init(void)
{
	if (wide_display)
		return;
	menu_world = game_screen;
	menu_world2 = VGAScreen2;
	wide_display = create((SDL_Rect){ 0, 0, WIDE_UI_WIDTH, WIDE_UI_HEIGHT }, false, true);
	wide_scratch = create((SDL_Rect){ 0, 0, WIDE_UI_WIDTH, WIDE_UI_HEIGHT }, false, false);
	wide_world = create(WIDE_WORLD, true, false);
	wide_world2 = create(WIDE_WORLD, true, false);
	render_context.wide = render_target_ref(wide_display);
}

static void use_worlds(bool wide)
{
	view_init();
	SDL_Surface *old_world = game_screen, *old_world2 = VGAScreen2;
	game_screen = wide ? wide_world : menu_world;
	VGAScreen2 = wide ? wide_world2 : menu_world2;
	if (VGAScreen == old_world)
		VGAScreen = game_screen;
	else if (VGAScreen == old_world2)
		VGAScreen = VGAScreen2;
	render_context.game = render_target_ref(game_screen);
	render_context.scratch = render_target_ref(VGAScreen2);
	render_context.present = render_target_ref(wide ? wide_display : VGAScreenSeg);
	render_context.view = wide ? VIEW_WIDE_CAMERA : RENDER_CLASSIC_VIEW;
	render_context.viewport = wide ? VIEW_WIDE_VIEWPORT : (SDL_Rect){ 0, 0, RENDER_CLASSIC_VIEW.w, RENDER_CLASSIC_VIEW.h };
}

bool view_in_gameplay(void)
{
	return gameplay;
}

void view_gameplay_begin(void)
{
	view_overlay_end();
	// Startup refuses to run without the HUD art the wide camera needs.
	assert(hud_art_ready());
	gameplay = true;
	use_worlds(true);
}

void view_gameplay_end(void)
{
	while (overlay_depth)
		view_overlay_end();
	if (!gameplay)
		return;
	use_worlds(false);
	gameplay = false;
}

void view_overlay_begin(void)
{
	if (!gameplay || overlay_depth++)
		return;
	saved_seg = VGAScreenSeg;
	saved_screen = VGAScreen;
	saved_screen2 = VGAScreen2;
	render_target_ref(wide_display)->origin = OVERLAY_ORIGIN;
	render_target_ref(wide_scratch)->origin = OVERLAY_ORIGIN;
	if (VGAScreen == VGAScreenSeg)
		VGAScreen = wide_display;
	VGAScreenSeg = wide_display;
	VGAScreen2 = wide_scratch;
}

void view_overlay_end(void)
{
	if (!overlay_depth || --overlay_depth)
		return;
	render_target_ref(wide_display)->origin = (SDL_Point){ 0, 0 };
	render_target_ref(wide_scratch)->origin = (SDL_Point){ 0, 0 };
	VGAScreenSeg = saved_seg;
	VGAScreen = saved_screen;
	VGAScreen2 = saved_screen2;
}

SDL_Surface *view_presented(SDL_Surface *surface)
{
	// Outside gameplay a classic screen keeps its layout, framed in the wide view.
	SDL_Surface *shown = gameplay ? (surface == VGAScreenSeg ? wide_display : surface) : menu_frames_present(surface);
	view_set_classic_origin(menu_frames_canvas(shown) ? &(SDL_Point){ FRAMED_SCREEN_X, FRAMED_SCREEN_Y } : NULL);
	return shown;
}

void view_presented_canvas(SDL_Surface *surface)
{
	presented_canvas = surface;
}

SDL_Point view_classic_origin(void)
{
	if (origin_override)
		return classic_origin_override;
	if (wide_display && presented_canvas == wide_display)
		return (SDL_Point){ -OVERLAY_ORIGIN.x, -OVERLAY_ORIGIN.y };
	return (SDL_Point){ 0, 0 };
}

void view_set_classic_origin(const SDL_Point *origin)
{
	origin_override = origin != NULL;
	if (origin)
		classic_origin_override = *origin;
}

void view_canvas_to_classic(Sint32 *x, Sint32 *y)
{
	const SDL_Point origin = view_classic_origin();
	*x -= origin.x;
	*y -= origin.y;
}

void view_classic_to_canvas(Sint32 *x, Sint32 *y)
{
	const SDL_Point origin = view_classic_origin();
	*x += origin.x;
	*y += origin.y;
}
