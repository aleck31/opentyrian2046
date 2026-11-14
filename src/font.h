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
#ifndef FONT_H
#define FONT_H

#ifdef WITH_SDL3
#include <SDL3/SDL.h>
#else
#ifdef WITH_SDL
#include <SDL.h>
#else
#include <SDL2/SDL.h>
#endif
#endif

#include "render.h"

#include <stdbool.h>
#include <stdint.h>

typedef enum
{
	large_font = 0,
	normal_font = 1,
	small_font = 2
}
Font;

typedef enum
{
	left_aligned,
	centered,
	right_aligned
}
FontAlignment;

// The sprite tables FONT_SHAPES, SMALL_FONT_SHAPES and TINY_FONT.
typedef enum { FACE_LARGE, FACE_NORMAL, FACE_TINY, FACE_COUNT } FontFace;

// A blank glyph (space) has no image.
typedef struct { const RenderImage *image; int advance; } Glyph;

typedef struct
{
	RenderEffect effect;
	Uint8 highlight;        // value added inside ~…~; 0: '~' changes nothing
	Uint8 missing_advance;  // advance of a character the face lacks: 0 or 1
	Uint8 shadow;           // offset of a dark copy drawn under each glyph; 0: none
} TextStyle;

// Code points of one string: UTF-8 when it is valid UTF-8 with a non-ASCII byte, else CP437.
typedef struct { const char *next; bool utf8; } TextCursor;

TextCursor text_cursor(const char *text);
bool text_next(TextCursor *cursor, uint32_t *codepoint);
bool font_glyph(FontFace face, uint32_t codepoint, Glyph *out);
// The glyph a styled run places: without an image and with the style's missing advance where the face lacks one.
Glyph text_glyph(FontFace face, uint32_t codepoint, const TextStyle *style);
int text_width(const char *text, FontFace face, const TextStyle *style);
void text_draw(SDL_Surface *surface, int x, int y, const char *text, FontFace face, const TextStyle *style, Uint8 hue, int value);

void draw_font_hv_shadow(SDL_Surface *, int x, int y, const char *text, Font, FontAlignment, Uint8 hue, Sint8 value, bool black, int shadow_dist);
void draw_font_hv_full_shadow(SDL_Surface *, int x, int y, const char *text, Font, FontAlignment, Uint8 hue, Sint8 value, bool black, int shadow_dist);

void draw_font_hv(SDL_Surface *, int x, int y, const char *text, Font, FontAlignment, Uint8 hue, Sint8 value);
void draw_font_hv_blend(SDL_Surface *, int x, int y, const char *text, Font, FontAlignment, Uint8 hue, Sint8 value);
void draw_font_dark(SDL_Surface *, int x, int y, const char *text, Font, FontAlignment, bool black);

#endif // FONT_H
