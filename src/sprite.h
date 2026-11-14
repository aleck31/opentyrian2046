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
#ifndef SPRITE_H
#define SPRITE_H

#include "opentyr.h"
#include "render.h"

#ifdef WITH_SDL3
#include <SDL3/SDL.h>
#else
#ifdef WITH_SDL
#include <SDL.h>
#else
#include <SDL2/SDL.h>
#endif
#endif

#include <assert.h>
#include <stdio.h>

#define FONT_SHAPES       0
#define SMALL_FONT_SHAPES 1
#define TINY_FONT         2
#define PLANET_SHAPES     3
#define FACE_SHAPES       4
#define OPTION_SHAPES     5 /*Also contains help shapes*/
#define WEAPON_SHAPES     6
#define EXTRA_SHAPES      7 /*Used for Ending pics*/

#define SPRITE_TABLES_MAX        8
#define SPRITES_PER_TABLE_MAX  152

typedef struct
{
	Uint16 width, height;
	RenderImage image;
}
Sprite;

typedef struct
{
	unsigned int count;
	Sprite sprite[SPRITES_PER_TABLE_MAX];
}
Sprite_array;

extern Sprite_array sprite_table[SPRITE_TABLES_MAX];  // fka shapearray, shapex, shapey, shapesize, shapexist, maxshape

static inline Sprite *sprite(unsigned int table, unsigned int index)
{
	assert(table < COUNTOF(sprite_table));
	assert(index < COUNTOF(sprite_table->sprite));
	return &sprite_table[table].sprite[index];
}

static inline bool sprite_exists(unsigned int table, unsigned int index)
{
	return sprite(table, index)->image.pixels != NULL;
}
static inline Uint16 get_sprite_width(unsigned int table, unsigned int index)
{
	return (sprite_exists(table, index) ? sprite(table, index)->width : 0);
}
static inline Uint16 get_sprite_height(unsigned int table, unsigned int index)
{
	return (sprite_exists(table, index) ? sprite(table, index)->height : 0);
}

// Binds table `table` from the pack's img/<filename>.
void load_sprites_file(unsigned int table, const char *filename);
void free_sprites(unsigned int table);

void blit_sprite(SDL_Surface *, int x, int y, unsigned int table, unsigned int index); // JE_newDrawCShapeNum
void blit_sprite_blend(SDL_Surface *, int x, int y, unsigned int table, unsigned int index); // JE_newDrawCShapeTrick
void blit_sprite_hv_unsafe(SDL_Surface *, int x, int y, unsigned int table, unsigned int index, Uint8 hue, Sint8 value); // JE_newDrawCShapeBright
void blit_sprite_hv(SDL_Surface *, int x, int y, unsigned int table, unsigned int index, Uint8 hue, Sint8 value); // JE_newDrawCShapeAdjust
void blit_sprite_hv_blend(SDL_Surface *, int x, int y, unsigned int table, unsigned int index, Uint8 hue, Sint8 value); // JE_newDrawCShapeModify
void blit_sprite_dark(SDL_Surface *, int x, int y, unsigned int table, unsigned int index, bool black); // JE_newDrawCShapeDarken, JE_newDrawCShapeShadow

// A frame table's image, drawn in place of a frame's cells: span 2 replaces the 2x2 cells slot, +1, +19 and +20, span 1
// the cell slot; it draws at the cells' top-left plus (dx, dy).
typedef struct { Uint16 slot; Uint8 span; Sint8 dx, dy; RenderImage image; } SpriteFrame;
// Frames sorted by slot.
typedef struct { unsigned int count; SpriteFrame *frames; } SpriteFrames;

// The pack's frame table `name`.
void sprite_frames_load(SpriteFrames *frames, const char *name);
void sprite_frames_free(SpriteFrames *frames);
// The frame whose top-left cell is `slot`, with that span; else NULL.
const SpriteFrame *sprite_frame(const SpriteFrames *frames, unsigned int slot, unsigned int span);

// Cells 1..count of a 12x14 sheet; the 2x2 blits draw `frames` in place of their cells.
typedef struct
{
	unsigned int count;
	RenderImage *images;
	const SpriteFrames *frames;
}
Sprite2_array;

// The cash pickup pieces for spriteSheet11 frames, drawn by the enemy code rather than through the 2x2 blits.
extern SpriteFrames pickupFrames;

// Shop icons and arrows sprite sheet.
extern Sprite2_array shopSpriteSheet;  // fka shapes6

// Explosions sprite sheet.
extern Sprite2_array explosionSpriteSheet;  // fka shapes6

// Enemy sprite sheet banks.
extern Sprite2_array enemySpriteSheets[4];  // fka eShapes1, eShapes2, eShapes3, eShapes4
extern Uint8 enemySpriteSheetIds[4];  // fka enemyShapeTables

// Destruct sprite sheet.
extern Sprite2_array destructSpriteSheet;  // fka shapes6

// Static sprite sheets.  Player shots, player ships, power-ups, coins, etc.
extern Sprite2_array spriteSheet8;  // fka shapesC1
extern Sprite2_array spriteSheet9;  // fka shapes9
extern Sprite2_array spriteSheet10;  // fka eShapes6
extern Sprite2_array spriteSheet11;  // fka eShapes5
extern Sprite2_array spriteSheet12;  // fka shapesW2
extern Sprite2_array spriteSheetT2000; // fka shapesT2k

#ifdef __CDROM__
void JE_loadCompShapes(Sprite2_array *, char s, char s2);
#else
void JE_loadCompShapes(Sprite2_array *, char s);
#endif

// Decodes an original Sprite2 sheet (a user's custom ship): classic planes only; false when malformed.
bool sprite2_decode(Sprite2_array *, const Uint8 *data, size_t size);

void free_sprite2s(Sprite2_array *);

void blit_sprite2(SDL_Surface *, int x, int y, Sprite2_array, unsigned int index);
void blit_sprite2_clip(SDL_Surface *, int x, int y, Sprite2_array, unsigned int index);
void blit_sprite2_blend(SDL_Surface *,  int x, int y, Sprite2_array, unsigned int index);
void blit_sprite2_darken(SDL_Surface *, int x, int y, Sprite2_array, unsigned int index);
void blit_sprite2_filter(SDL_Surface *, int x, int y, Sprite2_array, unsigned int index, Uint8 filter);
// Each pixel keeps its hue; brightness moves by `value` (RENDER_SHADE).
void blit_sprite2_shade(SDL_Surface *, int x, int y, Sprite2_array, unsigned int index, Sint8 value);
void blit_sprite2_filter_clip(SDL_Surface *, int x, int y, Sprite2_array, unsigned int index, Uint8 filter);

void blit_sprite2x2(SDL_Surface *, int x, int y, Sprite2_array, unsigned int index);
void blit_sprite2x2_clip(SDL_Surface *, int x, int y, Sprite2_array, unsigned int index);
void blit_sprite2x2_blend(SDL_Surface *, int x, int y, Sprite2_array, unsigned int index);
void blit_sprite2x2_darken(SDL_Surface *, int x, int y, Sprite2_array, unsigned int index);
void blit_sprite2x2_filter(SDL_Surface *, int x, int y, Sprite2_array, unsigned int index, Uint8 filter);
void blit_sprite2x2_filter_clip(SDL_Surface *, int x, int y, Sprite2_array, unsigned int index, Uint8 filter);

void JE_loadMainShapeTables(const char *shpfile);
void free_main_shape_tables(void);

#endif // SPRITE_H
