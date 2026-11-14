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
#ifndef VIDEO_H
#define VIDEO_H

#include "opentyr.h"

#include <SDL3/SDL.h>

#include "render.h"

#define vga_width CLASSIC_UI_WIDTH
#define vga_height CLASSIC_UI_HEIGHT

extern int fullscreen_display; // -1 means windowed

extern SDL_Surface *VGAScreen, *VGAScreenSeg;
extern SDL_Surface *game_screen;
extern SDL_Surface *VGAScreen2;

extern SDL_Window *main_window;

#if defined(__ANDROID__) || defined(ANDROID)
typedef struct SDL_PixelFormatDetails *SDL_PixelFormatDetailsPtr;
extern SDL_PixelFormatDetailsPtr main_window_tex_format;
#else
extern const SDL_PixelFormatDetails *main_window_tex_format;
#endif

void init_video(void);

void video_on_win_resize(void);
void reinit_fullscreen(int new_display);
void toggle_fullscreen(void);

void deinit_video(void);

void JE_clr256(SDL_Surface *);
void JE_showVGA(void);

// SDL_EVENT_RENDER_DEVICE_RESET: the texture is recreated at the next presentation.
void video_render_device_reset(void);
void mapScreenPointToWindow(Sint32 *inout_x, Sint32 *inout_y);
void mapWindowPointToScreen(Sint32 *inout_x, Sint32 *inout_y);
void scaleWindowDistanceToScreen(Sint32 *inout_x, Sint32 *inout_y);
void scaleWindowDistanceToClassic(Sint32 *inout_x, Sint32 *inout_y);
#ifdef OPENTYRIAN_DEV_HARNESS
// Resizes the desktop window and aborts unless it takes exactly that size.
void video_harness_window_size(int w, int h);
#endif

#endif /* VIDEO_H */
