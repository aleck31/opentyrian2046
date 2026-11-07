#ifndef VIEW_H
#define VIEW_H

#include "render.h"

typedef enum { VIEW_WIDE, VIEW_CLASSIC } ViewMode;

enum { WIDE_UI_WIDTH = 384, WIDE_UI_HEIGHT = 216, WIDE_COLUMN_WIDTH = 32 };

// The wide camera and its place on the 384x216 canvas.
static const SDL_Rect VIEW_WIDE_CAMERA = { -4, -28, 320, 216 };
static const SDL_Rect VIEW_WIDE_VIEWPORT = { 32, 0, 320, 216 };

// Setup -> Graphics -> View, saved in the cfg; gameplay applies it at level start and on a live switch.
extern ViewMode view_setting;
// The 384x216 display of the wide camera; its HUD columns stay current in both cameras.
extern SDL_Surface *wide_display;

void view_init(void);
bool view_wide(void);
// Whether a level is running; its presentations show the camera, never a framed classic screen.
bool view_in_gameplay(void);
void view_gameplay_begin(void);
void view_gameplay_end(void);
// Applies a changed setting at the start of the next gameplay tick.
void view_request(ViewMode mode);
void view_tick(void);
// True during the tick a camera switch starts: the new camera's world surfaces hold no previous frame.
bool view_history_fresh(void);
// Modal and end-of-level drawing in classic playfield coordinates lands on the wide playfield's classic crop.
void view_overlay_begin(void);
void view_overlay_end(void);
/* Classic display coordinates are the 320x200 frame that hit-tests, the mouse cursor and pointer steering use; the
 * classic camera's playfield starts at its origin. The presented canvas shows that frame at view_classic_origin():
 * (0,0) on the classic canvas, (60,28) on the wide display during gameplay and its modal overlays, or the origin a
 * pillarboxed screen sets with view_set_classic_origin. Pointer input goes through view_canvas_to_classic. */
SDL_Point view_classic_origin(void);
// Overrides the origin while the presented canvas shows a pillarboxed classic screen; NULL clears it.
void view_set_classic_origin(const SDL_Point *origin);
void view_canvas_to_classic(Sint32 *x, Sint32 *y);
void view_classic_to_canvas(Sint32 *x, Sint32 *y);
// Records the canvas each presentation shows.
void view_presented_canvas(SDL_Surface *surface);
// The surface a presentation of `surface` shows.
SDL_Surface *view_presented(SDL_Surface *surface);

#endif
