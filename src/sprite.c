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
#include "sprite.h"
#include "hd_assets.h"

#include "file.h"
#include "opentyr.h"
#include "video.h"

#include <assert.h>
#include <ctype.h>
#include <stdlib.h>

EXTATTR Sprite_array sprite_table[SPRITE_TABLES_MAX];

Sprite2_array shopSpriteSheet;

Sprite2_array explosionSpriteSheet;

Sprite2_array enemySpriteSheets[4];
Uint8 enemySpriteSheetIds[4];

Sprite2_array destructSpriteSheet;

Sprite2_array spriteSheet8;
Sprite2_array spriteSheet9;
Sprite2_array spriteSheet10;
Sprite2_array spriteSheet11;
Sprite2_array spriteSheet12;
Sprite2_array spriteSheetT2000;

static void decode_sprite(Sprite *sprite)
{
	const int size = sprite->width * sprite->height;
	Uint8 *pixels = calloc(size, 1), *coverage = calloc(size, 1);
	int offset = 0, x = 0;
	for (unsigned int i = 0; i < sprite->size; ++i)
	{
		Uint8 byte = sprite->data[i];
		if (byte == 255)
		{
			int skip = sprite->data[++i];
			offset += skip;
			x += skip;
		}
		else if (byte == 254)
		{
			offset += sprite->width - x;
			x = sprite->width;
		}
		else if (byte == 253)
		{
			++offset;
			++x;
		}
		else
		{
			if (offset >= 0 && offset < size)
			{
				pixels[offset] = byte;
				coverage[offset] = 1;
			}
			++offset;
			++x;
		}
		if (x >= sprite->width)
		{
			offset += sprite->width - x;
			x = 0;
		}
	}
	render_image_init(&sprite->image, sprite->width, sprite->height, pixels, coverage);
	free(pixels);
	free(coverage);
}

void load_sprites_file(unsigned int table, const char *filename)
{
	free_sprites(table);
	FILE *f = dir_fopen_die(data_dir(), filename, "rb");

	load_sprites(table, f);
	HDBank *bank = hd_bank_open(data_dir(), filename, 5);
	for (unsigned int i = 0; i < sprite_table[table].count; ++i)
		hd_bank_apply(bank, table, i, &sprite(table, i)->image);
	hd_bank_close(bank);

	efclose(f);
}

void load_sprites(unsigned int table, FILE *f)
{
	free_sprites(table);
	
	Uint16 temp;
	fread_u16_die(&temp, 1, f);
	
	sprite_table[table].count = temp;
	
	assert(sprite_table[table].count <= SPRITES_PER_TABLE_MAX);
	
	for (unsigned int i = 0; i < sprite_table[table].count; ++i)
	{
		Sprite * const cur_sprite = sprite(table, i);

		bool populated;
		fread_bool_die(&populated, f);
		if (!populated) // sprite is empty
			continue;
		
		fread_u16_die(&cur_sprite->width,  1, f);
		fread_u16_die(&cur_sprite->height, 1, f);
		fread_u16_die(&cur_sprite->size,   1, f);
		
		cur_sprite->data = malloc(cur_sprite->size);
		
		fread_u8_die(cur_sprite->data, cur_sprite->size, f);
		decode_sprite(cur_sprite);
	}
}

void free_sprites(unsigned int table)
{
	for (unsigned int i = 0; i < sprite_table[table].count; ++i)
	{
		Sprite * const cur_sprite = sprite(table, i);
		
		cur_sprite->width  = 0;
		cur_sprite->height = 0;
		cur_sprite->size   = 0;
		
		render_image_free(&cur_sprite->image);
		free(cur_sprite->data);
		cur_sprite->data = NULL;
	}
	
	sprite_table[table].count = 0;
}

void blit_sprite(SDL_Surface *surface, int x, int y, unsigned int table, unsigned int index)
{
	if (index >= sprite_table[table].count || !sprite_exists(table, index))
		return;
	render_blit(surface, x, y, &sprite(table, index)->image, RENDER_COPY, 0, 0, false);
}

void blit_sprite_blend(SDL_Surface *surface, int x, int y, unsigned int table, unsigned int index)
{
	if (index >= sprite_table[table].count || !sprite_exists(table, index))
		return;
	render_blit(surface, x, y, &sprite(table, index)->image, RENDER_BLEND, 0, 0, false);
}

void blit_sprite_hv_unsafe(SDL_Surface *surface, int x, int y, unsigned int table, unsigned int index, Uint8 hue, Sint8 value)
{
	if (index >= sprite_table[table].count || !sprite_exists(table, index))
		return;
	render_blit(surface, x, y, &sprite(table, index)->image, RENDER_HV_UNSAFE, hue << 4, value, false);
}

void blit_sprite_hv(SDL_Surface *surface, int x, int y, unsigned int table, unsigned int index, Uint8 hue, Sint8 value)
{
	if (index >= sprite_table[table].count || !sprite_exists(table, index))
		return;
	render_blit(surface, x, y, &sprite(table, index)->image, RENDER_HV, hue << 4, value, false);
}

void blit_sprite_hv_blend(SDL_Surface *surface, int x, int y, unsigned int table, unsigned int index, Uint8 hue, Sint8 value)
{
	if (index >= sprite_table[table].count || !sprite_exists(table, index))
		return;
	render_blit(surface, x, y, &sprite(table, index)->image, RENDER_HV_BLEND, hue << 4, value, false);
}

void blit_sprite_dark(SDL_Surface *surface, int x, int y, unsigned int table, unsigned int index, bool black)
{
	if (index >= sprite_table[table].count || !sprite_exists(table, index))
		return;
	render_blit(surface, x, y, &sprite(table, index)->image, black ? RENDER_BLACK : RENDER_DARK, 0, 0, false);
}

#ifdef __CDROM__
void JE_loadCompShapes(Sprite2_array *sprite2s, char s, char s2)
#else
void JE_loadCompShapes(Sprite2_array *sprite2s, char s)
#endif
{
	free_sprite2s(sprite2s);

	char buffer[20];
#ifdef __CDROM__
    if (s2 == 0) {
        memset(buffer, 0, sizeof(buffer));
#endif
        snprintf(buffer, sizeof(buffer), "newsh%c.shp", tolower((unsigned char)s));
#ifdef __CDROM__
    } else {
        memset(buffer, 0, sizeof(buffer));
        snprintf(buffer, sizeof(buffer), "newsh%c%c.shp", tolower((unsigned char)s), tolower((unsigned char)s2));
    }
#endif
	FILE *f = dir_fopen_die(data_dir(), buffer, "rb");
	
	sprite2s->size = ftell_eof(f);
	
	JE_loadCompShapesB(sprite2s, f);
	hd_sprite2_load(sprite2s, data_dir(), buffer);
	
	efclose(f);
}

void JE_loadCompShapesB(Sprite2_array *sprite2s, FILE *f)
{
	assert(sprite2s->data == NULL);

	sprite2s->data = malloc(sprite2s->size);
	fread_u8_die(sprite2s->data, sprite2s->size, f);
	sprite2s->count = SDL_Swap16LE(*(Uint16 *)sprite2s->data) / 2;
	sprite2s->images = calloc(sprite2s->count, sizeof(*sprite2s->images));
	if (!sprite2s->images)
		abort();
	for (unsigned int i = 0; i < sprite2s->count; ++i)
	{
		Uint8 pixels[12 * 14] = { 0 }, coverage[12 * 14] = { 0 };
		const Uint8 *data = sprite2s->data + SDL_Swap16LE(((Uint16 *)sprite2s->data)[i]);
		int offset = 0;
		for (; *data != 15; ++data)
		{
			offset += *data & 15;
			unsigned int count = *data >> 4;
			while (count--)
			{
				++data;
				if (offset < 12 * 14)
				{
					pixels[offset] = *data;
					coverage[offset] = 1;
				}
				++offset;
			}
		}
		render_image_init(&sprite2s->images[i], 12, 14, pixels, coverage);
	}
}

void hd_sprite2_load(Sprite2_array *sprites, const char *dir, const char *name)
{
	HDBank *bank = hd_bank_open(dir, name, 2);
	for (unsigned int i = 0; i < sprites->count; ++i)
		hd_bank_apply(bank, 0, i + 1, &sprites->images[i]);
	hd_bank_close(bank);
}

void free_sprite2s(Sprite2_array *sprite2s)
{
	for (unsigned int i = 0; i < sprite2s->count; ++i)
		render_image_free(&sprite2s->images[i]);
	free(sprite2s->images);
	sprite2s->images = NULL;
	sprite2s->count = 0;
	free(sprite2s->data);
	sprite2s->data = NULL;

	sprite2s->size = 0;
}

void blit_sprite2(SDL_Surface *surface, int x, int y, Sprite2_array sprites, unsigned int index)
{
	if (index == 0 || index > sprites.count)
		return;
	render_blit(surface, x, y, &sprites.images[index - 1], RENDER_COPY, 0, 0, false);
}

void blit_sprite2_clip(SDL_Surface *surface, int x, int y, Sprite2_array sprites, unsigned int index)
{
	if (index == 0 || index > sprites.count)
		return;
	render_blit(surface, x, y, &sprites.images[index - 1], RENDER_COPY, 0, 0, true);
}

void blit_sprite2_blend(SDL_Surface *surface, int x, int y, Sprite2_array sprites, unsigned int index)
{
	if (index == 0 || index > sprites.count)
		return;
	render_blit(surface, x, y, &sprites.images[index - 1], RENDER_BLEND, 0, 0, false);
}

void blit_sprite2_darken(SDL_Surface *surface, int x, int y, Sprite2_array sprites, unsigned int index)
{
	if (index == 0 || index > sprites.count)
		return;
	render_blit(surface, x, y, &sprites.images[index - 1], RENDER_DARK, 0, 0, false);
}

void blit_sprite2_shade(SDL_Surface *surface, int x, int y, Sprite2_array sprites, unsigned int index, Sint8 value)
{
	if (index == 0 || index > sprites.count)
		return;
	render_blit(surface, x, y, &sprites.images[index - 1], RENDER_SHADE, 0, value, false);
}

void blit_sprite2_filter(SDL_Surface *surface, int x, int y, Sprite2_array sprites, unsigned int index, Uint8 filter)
{
	if (index == 0 || index > sprites.count)
		return;
	render_blit(surface, x, y, &sprites.images[index - 1], RENDER_FILTER, filter, 0, false);
}

void blit_sprite2_filter_clip(SDL_Surface *surface, int x, int y, Sprite2_array sprites, unsigned int index, Uint8 filter)
{
	if (index == 0 || index > sprites.count)
		return;
	render_blit(surface, x, y, &sprites.images[index - 1], RENDER_FILTER, filter, 0, true);
}

// does not clip on left or right edges of surface
void blit_sprite2x2(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
	blit_sprite2(surface, x,      y,      sprite2s, index);
	blit_sprite2(surface, x + 12, y,      sprite2s, index + 1);
	blit_sprite2(surface, x,      y + 14, sprite2s, index + 19);
	blit_sprite2(surface, x + 12, y + 14, sprite2s, index + 20);
}

void blit_sprite2x2_clip(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
	blit_sprite2_clip(surface, x,      y,      sprite2s, index);
	blit_sprite2_clip(surface, x + 12, y,      sprite2s, index + 1);
	blit_sprite2_clip(surface, x,      y + 14, sprite2s, index + 19);
	blit_sprite2_clip(surface, x + 12, y + 14, sprite2s, index + 20);
}

// does not clip on left or right edges of surface
void blit_sprite2x2_blend(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
	blit_sprite2_blend(surface, x,      y,      sprite2s, index);
	blit_sprite2_blend(surface, x + 12, y,      sprite2s, index + 1);
	blit_sprite2_blend(surface, x,      y + 14, sprite2s, index + 19);
	blit_sprite2_blend(surface, x + 12, y + 14, sprite2s, index + 20);
}

// does not clip on left or right edges of surface
void blit_sprite2x2_darken(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
	blit_sprite2_darken(surface, x,      y,      sprite2s, index);
	blit_sprite2_darken(surface, x + 12, y,      sprite2s, index + 1);
	blit_sprite2_darken(surface, x,      y + 14, sprite2s, index + 19);
	blit_sprite2_darken(surface, x + 12, y + 14, sprite2s, index + 20);
}

// does not clip on left or right edges of surface
void blit_sprite2x2_filter(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index, Uint8 filter)
{
	blit_sprite2_filter(surface, x,      y,      sprite2s, index, filter);
	blit_sprite2_filter(surface, x + 12, y,      sprite2s, index + 1, filter);
	blit_sprite2_filter(surface, x,      y + 14, sprite2s, index + 19, filter);
	blit_sprite2_filter(surface, x + 12, y + 14, sprite2s, index + 20, filter);
}

void blit_sprite2x2_filter_clip(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index, Uint8 filter)
{
	blit_sprite2_filter_clip(surface, x,      y,      sprite2s, index, filter);
	blit_sprite2_filter_clip(surface, x + 12, y,      sprite2s, index + 1, filter);
	blit_sprite2_filter_clip(surface, x,      y + 14, sprite2s, index + 19, filter);
	blit_sprite2_filter_clip(surface, x + 12, y + 14, sprite2s, index + 20, filter);
}

void JE_loadMainShapeTables(const char *shpfile)
{
	enum { SHP_NUM = 13 };
	
	FILE *f = dir_fopen_die(data_dir(), shpfile, "rb");

	JE_word shpNumb;
	JE_longint shpPos[SHP_NUM + 1]; // +1 for storing file length
	
	fread_u16_die(&shpNumb, 1, f);
	assert(shpNumb + 1u == COUNTOF(shpPos));
	
	fread_s32_die(shpPos, shpNumb, f);
	
	efseek(f, 0, SEEK_END);
	for (unsigned int i = shpNumb; i < COUNTOF(shpPos); ++i)
		shpPos[i] = (JE_longint)eftell(f);

	int i;
	// fonts, interface, option sprites
	for (i = 0; i < 7; i++)
	{
		efseek(f, shpPos[i], SEEK_SET);

		load_sprites(i, f);
	}
	
	// player shot sprites
	spriteSheet8.size = shpPos[i + 1] - shpPos[i];
	JE_loadCompShapesB(&spriteSheet8, f);
	i++;
	
	// player ship sprites
	spriteSheet9.size = shpPos[i + 1] - shpPos[i];
	JE_loadCompShapesB(&spriteSheet9 , f);
	i++;
	
	// power-up sprites
	spriteSheet10.size = shpPos[i + 1] - shpPos[i];
	JE_loadCompShapesB(&spriteSheet10, f);
	i++;
	
	// coins, datacubes, etc sprites
	spriteSheet11.size = shpPos[i + 1] - shpPos[i];
	JE_loadCompShapesB(&spriteSheet11, f);
	i++;
	
	// more player shot sprites
	spriteSheet12.size = shpPos[i + 1] - shpPos[i];
	JE_loadCompShapesB(&spriteSheet12, f);
	i++;

	// tyrian 2000 ship sprites
	spriteSheetT2000.size = shpPos[i + 1] - shpPos[i];
	JE_loadCompShapesB(&spriteSheetT2000, f);
	
	HDBank *bank = hd_bank_open(data_dir(), shpfile, 1);
	for (unsigned int table = 0; table < 7; ++table)
		for (unsigned int slot = 0; slot < sprite_table[table].count; ++slot)
			hd_bank_apply(bank, table, slot, &sprite(table, slot)->image);
	Sprite2_array *sheets[] = { &spriteSheet8, &spriteSheet9, &spriteSheet10, &spriteSheet11, &spriteSheet12, &spriteSheetT2000 };
	for (unsigned int block = 0; block < COUNTOF(sheets); ++block)
		for (unsigned int slot = 0; slot < sheets[block]->count; ++slot)
			hd_bank_apply(bank, block + 7, slot + 1, &sheets[block]->images[slot]);
	hd_bank_close(bank);

	efclose(f);
}

void free_main_shape_tables(void)
{
	for (uint i = 0; i < COUNTOF(sprite_table); ++i)
		free_sprites(i);
	
	free_sprite2s(&spriteSheet8);
	free_sprite2s(&spriteSheet9);
	free_sprite2s(&spriteSheet10);
	free_sprite2s(&spriteSheet11);
	free_sprite2s(&spriteSheet12);
	free_sprite2s(&spriteSheetT2000);
}
