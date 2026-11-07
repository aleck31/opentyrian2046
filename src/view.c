#include "view.h"

#include "display_list.h"
#include "hud.h"
#include "menu_frames.h"
#include "video.h"

#include "dev_harness.h"

#include <stdlib.h>
#include <string.h>

ViewMode view_setting = VIEW_WIDE;
SDL_Surface *wide_display;

// The wide world covers the camera with room for the wave filter's reach and the flip smoothie's lower rows.
static const SDL_Rect WIDE_WORLD = { -12, -32, 344, 248 };
// Classic playfield coordinate (0, 0) on the wide display.
static const SDL_Point OVERLAY_ORIGIN = { -(32 + 24 + 4), -28 };

static SDL_Surface *classic_world, *classic_world2, *wide_world, *wide_world2, *wide_scratch;
static SDL_Surface *saved_seg, *saved_screen, *saved_screen2;
static ViewMode active = VIEW_CLASSIC, requested;
static bool gameplay, pending, origin_override, history_fresh;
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
	classic_world = game_screen;
	classic_world2 = VGAScreen2;
	wide_display = create((SDL_Rect){ 0, 0, WIDE_UI_WIDTH, WIDE_UI_HEIGHT }, false, true);
	wide_scratch = create((SDL_Rect){ 0, 0, WIDE_UI_WIDTH, WIDE_UI_HEIGHT }, false, false);
	wide_world = create(WIDE_WORLD, true, false);
	wide_world2 = create(WIDE_WORLD, true, false);
	render_context.wide = render_target_ref(wide_display);
}

bool view_wide(void)
{
	return gameplay && active == VIEW_WIDE;
}

static void apply(ViewMode mode)
{
	view_init();
	SDL_Surface *old_world = game_screen, *old_world2 = VGAScreen2;
	const bool wide = mode == VIEW_WIDE;
	game_screen = wide ? wide_world : classic_world;
	VGAScreen2 = wide ? wide_world2 : classic_world2;
	if (VGAScreen == old_world)
		VGAScreen = game_screen;
	else if (VGAScreen == old_world2)
		VGAScreen = VGAScreen2;
	render_context.game = render_target_ref(game_screen);
	render_context.scratch = render_target_ref(VGAScreen2);
	render_context.present = render_target_ref(wide ? wide_display : VGAScreenSeg);
	render_context.view = wide ? VIEW_WIDE_CAMERA : RENDER_CLASSIC_VIEW;
	render_context.viewport = wide ? VIEW_WIDE_VIEWPORT : (SDL_Rect){ 0, 0, RENDER_CLASSIC_VIEW.w, RENDER_CLASSIC_VIEW.h };
	active = mode;
}

bool view_in_gameplay(void)
{
	return gameplay;
}

void view_gameplay_begin(void)
{
	view_overlay_end();
	gameplay = true;
	pending = false;
#ifdef OPENTYRIAN_DEV_HARNESS
	const char *forced = getenv("OPENTYRIAN_VIEW");
	if (forced)
		view_setting = strcmp(forced, "classic") == 0 ? VIEW_CLASSIC : VIEW_WIDE;
#endif
	ViewMode mode = view_setting;
	// The wide camera needs its HUD art; without it the classic camera stays.
	if (mode == VIEW_WIDE && !hud_art_ready())
		mode = VIEW_CLASSIC;
	apply(mode);
}

void view_gameplay_end(void)
{
	while (overlay_depth)
		view_overlay_end();
	if (!gameplay)
		return;
	apply(VIEW_CLASSIC);
	gameplay = false;
	pending = false;
}

void view_request(ViewMode mode)
{
	requested = mode;
	pending = gameplay && mode != active;
}

void view_tick(void)
{
#ifdef OPENTYRIAN_DEV_HARNESS
	if (dev_harness_view_switch_due())
		view_request(active == VIEW_WIDE ? VIEW_CLASSIC : VIEW_WIDE);
#endif
	history_fresh = false;
	if (!pending)
		return;
	if (requested == VIEW_WIDE && !hud_art_ready())
	{
		pending = false;
		return;
	}
	pending = false;
	// A camera switch is a flush point: queued commands replay into the surfaces they were recorded for.
	display_list_reset();
	apply(requested);
	history_fresh = true;
}

bool view_history_fresh(void)
{
	return history_fresh;
}

void view_overlay_begin(void)
{
	if (!view_wide() || overlay_depth++)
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
	SDL_Surface *shown = view_wide() && surface == VGAScreenSeg ? wide_display : gameplay ? surface : menu_frames_present(surface);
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
