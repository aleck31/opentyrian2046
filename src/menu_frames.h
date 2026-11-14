#ifndef MENU_FRAMES_H
#define MENU_FRAMES_H

#include "opentyr.h"
#include "render.h"

// Classic 320x200 screens in the wide view: the screen at (32, 8) of a 384x216 canvas whose margins show a
// menu2046.hd2 frame. Gameplay presents the wide camera instead.
enum { FRAMED_SCREEN_X = 32, FRAMED_SCREEN_Y = 8 };

// The frame follows the picture a screen loads (JE_loadPic numbers, from 1) or, for a ']P' cutscene on black, the
// palette it copies; other full-screen loads (PCX, animations) leave index-0 margins.
void menu_frames_picture(unsigned int picture);
void menu_frames_cutscene(unsigned int palette);
void menu_frames_clear(void);
// A chosen frame shows from the next upload toward a palette (set_palette, a fade toward a palette); a fade to a
// solid colour keeps the outgoing screen's frame.
void menu_frames_palette_upload(void);

// The surface that presents `screen`: the framed canvas for a classic screen in the wide view, otherwise `screen`.
SDL_Surface *menu_frames_present(SDL_Surface *screen);
// Whether `surface` is the framed canvas (its classic screen is at FRAMED_SCREEN_X/Y).
bool menu_frames_canvas(const SDL_Surface *surface);
#ifdef OPENTYRIAN_DEV_HARNESS
// The frame now shown, as "<style>_p<palette>", or NULL for index-0 margins; whether menu2046.hd2 loaded.
const char *menu_frames_shown(void);
bool menu_frames_art(void);
// Visits every loaded frame piece at its manifest block (variant) and slot (side).
void menu_frames_each(void (*visit)(unsigned int block, unsigned int slot, const RenderImage *image));
#endif

#endif
