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
bool view_in_gameplay(void);
void view_gameplay_begin(void);
void view_gameplay_end(void);
// Applies a changed setting at the start of the next gameplay tick.
void view_request(ViewMode mode);
void view_tick(void);
// Modal and end-of-level drawing in classic playfield coordinates lands on the wide playfield's classic crop.
void view_overlay_begin(void);
void view_overlay_end(void);
// The display the camera copies into and the surface a presentation of `surface` shows.
SDL_Surface *view_display(void);
SDL_Surface *view_presented(SDL_Surface *surface);

#endif
