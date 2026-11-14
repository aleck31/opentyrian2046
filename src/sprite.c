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

#include "file.h"
#include "pack.h"
#include "opentyr.h"
#include "video.h"

#include <assert.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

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

SpriteFrames pickupFrames;
static SpriteFrames shipFrames;

static void pack_missing(const char *name)
{
	char what[64];
	snprintf(what, sizeof(what), "%s is missing", name);
	pack_fail(what);
}

// Binds sprite table `table` from group `group` of a bank: slot count from the group, one image per populated slot.
static void bind_sprites(unsigned int table, const PackBank *bank, unsigned int group)
{
	free_sprites(table);
	sprite_table[table].count = pack_bank_slots(bank, group);
	if (sprite_table[table].count > SPRITES_PER_TABLE_MAX)
		pack_fail("a sprite table is too large");
	for (unsigned int slot = 0; slot < sprite_table[table].count; ++slot)
	{
		PackImage record;
		if (!pack_image(bank, group, slot, &record))
			continue;
		Sprite *cur_sprite = sprite(table, slot);
		cur_sprite->width = record.width;
		cur_sprite->height = record.height;
		pack_image_bind(&cur_sprite->image, bank, &record);
	}
}

// Binds a Sprite2 sheet from group `group` of a bank; its cells are slots 1 to the group's slot count.
static void bind_sprite2s(Sprite2_array *sprite2s, const PackBank *bank, unsigned int group)
{
	free_sprite2s(sprite2s);
	sprite2s->count = pack_bank_slots(bank, group);
	sprite2s->images = calloc(sprite2s->count + 1, sizeof(*sprite2s->images));
	if (!sprite2s->images)
		abort();
	for (unsigned int slot = 1; slot <= sprite2s->count; ++slot)
	{
		PackImage record;
		if (!pack_image(bank, group, slot, &record))
			pack_fail("a sprite sheet lacks a cell");
		pack_image_bind(&sprite2s->images[slot - 1], bank, &record);
	}
}

void load_sprites_file(unsigned int table, const char *filename)
{
	char name[40];
	PackBank bank;
	snprintf(name, sizeof(name), "img/%s", filename);
	if (!pack_bank(name, &bank))
		pack_missing(name);
	bind_sprites(table, &bank, table);
}

void free_sprites(unsigned int table)
{
	for (unsigned int i = 0; i < sprite_table[table].count; ++i)
	{
		Sprite * const cur_sprite = sprite(table, i);
		cur_sprite->width  = 0;
		cur_sprite->height = 0;
		render_image_free(&cur_sprite->image);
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
	char name[24];
#ifdef __CDROM__
	if (s2 != 0)
		snprintf(name, sizeof(name), "img/newsh%c%c.shp", tolower((unsigned char)s), tolower((unsigned char)s2));
	else
#endif
	snprintf(name, sizeof(name), "img/newsh%c.shp", tolower((unsigned char)s));
	const Uint64 start = SDL_GetTicksNS();
	PackBank bank;
	if (!pack_bank(name, &bank))
		pack_missing(name);
	bind_sprite2s(sprite2s, &bank, 0);
	pack_bind_report(name, bank.records, start);
}

bool sprite2_decode(Sprite2_array *sprite2s, const Uint8 *data, size_t size)
{
	free_sprite2s(sprite2s);
	if (size < 2)
		return false;
	const unsigned int count = (data[0] | data[1] << 8) / 2;
	if (!count || 2 * (size_t)count > size)
		return false;
	sprite2s->images = calloc(count, sizeof(*sprite2s->images));
	if (!sprite2s->images)
		abort();
	for (unsigned int i = 0; i < count; ++i)
	{
		Uint8 pixels[12 * 14] = { 0 }, coverage[12 * 14] = { 0 };
		size_t cursor = data[2 * i] | data[2 * i + 1] << 8;
		int offset = 0;
		for (; cursor < size && data[cursor] != 15; ++cursor)
		{
			offset += data[cursor] & 15;
			unsigned int run = data[cursor] >> 4;
			while (run-- && ++cursor < size)
			{
				if (offset < 12 * 14)
				{
					pixels[offset] = data[cursor];
					coverage[offset] = 1;
				}
				++offset;
			}
		}
		render_image_init(&sprite2s->images[i], 12, 14, pixels, coverage);
		sprite2s->count = i + 1;
	}
	return true;
}

void free_sprite2s(Sprite2_array *sprite2s)
{
	for (unsigned int i = 0; i < sprite2s->count; ++i)
		render_image_free(&sprite2s->images[i]);
	free(sprite2s->images);
	sprite2s->images = NULL;
	sprite2s->count = 0;
	sprite2s->frames = NULL;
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

// A frame of the sheet replaces the four cells and draws as one image with the same effect.
static bool blit_frame(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index, RenderEffect effect, Uint8 hue, Sint8 value, bool clip)
{
	const SpriteFrame *frame = sprite_frame(sprite2s.frames, index, 2);
	if (frame)
		render_blit(surface, x + frame->dx, y + frame->dy, &frame->image, effect, hue, value, clip);
	return frame != NULL;
}

// does not clip on left or right edges of surface
void blit_sprite2x2(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
	if (blit_frame(surface, x, y, sprite2s, index, RENDER_COPY, 0, 0, false))
		return;
	blit_sprite2(surface, x,      y,      sprite2s, index);
	blit_sprite2(surface, x + 12, y,      sprite2s, index + 1);
	blit_sprite2(surface, x,      y + 14, sprite2s, index + 19);
	blit_sprite2(surface, x + 12, y + 14, sprite2s, index + 20);
}

void blit_sprite2x2_clip(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
	if (blit_frame(surface, x, y, sprite2s, index, RENDER_COPY, 0, 0, true))
		return;
	blit_sprite2_clip(surface, x,      y,      sprite2s, index);
	blit_sprite2_clip(surface, x + 12, y,      sprite2s, index + 1);
	blit_sprite2_clip(surface, x,      y + 14, sprite2s, index + 19);
	blit_sprite2_clip(surface, x + 12, y + 14, sprite2s, index + 20);
}

// does not clip on left or right edges of surface
void blit_sprite2x2_blend(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
	if (blit_frame(surface, x, y, sprite2s, index, RENDER_BLEND, 0, 0, false))
		return;
	blit_sprite2_blend(surface, x,      y,      sprite2s, index);
	blit_sprite2_blend(surface, x + 12, y,      sprite2s, index + 1);
	blit_sprite2_blend(surface, x,      y + 14, sprite2s, index + 19);
	blit_sprite2_blend(surface, x + 12, y + 14, sprite2s, index + 20);
}

// does not clip on left or right edges of surface
void blit_sprite2x2_darken(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index)
{
	if (blit_frame(surface, x, y, sprite2s, index, RENDER_DARK, 0, 0, false))
		return;
	blit_sprite2_darken(surface, x,      y,      sprite2s, index);
	blit_sprite2_darken(surface, x + 12, y,      sprite2s, index + 1);
	blit_sprite2_darken(surface, x,      y + 14, sprite2s, index + 19);
	blit_sprite2_darken(surface, x + 12, y + 14, sprite2s, index + 20);
}

// does not clip on left or right edges of surface
void blit_sprite2x2_filter(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index, Uint8 filter)
{
	if (blit_frame(surface, x, y, sprite2s, index, RENDER_FILTER, filter, 0, false))
		return;
	blit_sprite2_filter(surface, x,      y,      sprite2s, index, filter);
	blit_sprite2_filter(surface, x + 12, y,      sprite2s, index + 1, filter);
	blit_sprite2_filter(surface, x,      y + 14, sprite2s, index + 19, filter);
	blit_sprite2_filter(surface, x + 12, y + 14, sprite2s, index + 20, filter);
}

void blit_sprite2x2_filter_clip(SDL_Surface *surface, int x, int y, Sprite2_array sprite2s, unsigned int index, Uint8 filter)
{
	if (blit_frame(surface, x, y, sprite2s, index, RENDER_FILTER, filter, 0, true))
		return;
	blit_sprite2_filter_clip(surface, x,      y,      sprite2s, index, filter);
	blit_sprite2_filter_clip(surface, x + 12, y,      sprite2s, index + 1, filter);
	blit_sprite2_filter_clip(surface, x,      y + 14, sprite2s, index + 19, filter);
	blit_sprite2_filter_clip(surface, x + 12, y + 14, sprite2s, index + 20, filter);
}

void sprite_frames_free(SpriteFrames *frames)
{
	for (unsigned int i = 0; i < frames->count; ++i)
		render_image_free(&frames->frames[i].image);
	free(frames->frames);
	*frames = (SpriteFrames){ 0 };
}

void sprite_frames_load(SpriteFrames *frames, const char *name)
{
	PackBank bank;
	sprite_frames_free(frames);
	if (!pack_bank(name, &bank))
		pack_missing(name);
	frames->frames = calloc(bank.records + 1, sizeof(*frames->frames));
	if (!frames->frames)
		abort();
	for (unsigned int i = 0; i < bank.records; ++i)
	{
		PackImage record;
		pack_image_at(&bank, i, &record);
		if (record.group != 0 || (record.span != 1 && record.span != 2))
			pack_fail("a frame table is damaged");
		SpriteFrame *frame = &frames->frames[frames->count++];
		*frame = (SpriteFrame){ record.slot, record.span, record.dx, record.dy, { 0 } };
		pack_image_bind(&frame->image, &bank, &record);
	}
}

const SpriteFrame *sprite_frame(const SpriteFrames *frames, unsigned int slot, unsigned int span)
{
	if (!frames)
		return NULL;
	unsigned int low = 0, high = frames->count;
	while (low < high)
	{
		const unsigned int mid = low + (high - low) / 2;
		if (frames->frames[mid].slot < slot)
			low = mid + 1;
		else
			high = mid;
	}
	return low < frames->count && frames->frames[low].slot == slot && frames->frames[low].span == span ? &frames->frames[low] : NULL;
}

void JE_loadMainShapeTables(const char *shpfile)
{
	const Uint64 start = SDL_GetTicksNS();
	char name[40];
	PackBank bank;
	snprintf(name, sizeof(name), "img/%s", shpfile);
	if (!pack_bank(name, &bank))
		pack_missing(name);
	// Fonts, interface and option sprites, then the sheets: player shots, ships, power-ups, coins and datacubes, more
	// player shots and the Tyrian 2000 ships.
	for (unsigned int table = 0; table < 7; ++table)
		bind_sprites(table, &bank, table);
	Sprite2_array *sheets[] = { &spriteSheet8, &spriteSheet9, &spriteSheet10, &spriteSheet11, &spriteSheet12, &spriteSheetT2000 };
	for (unsigned int sheet = 0; sheet < COUNTOF(sheets); ++sheet)
		bind_sprite2s(sheets[sheet], &bank, 7 + sheet);
	pack_bind_report(name, bank.records, start);
	// The redrawn ships are whole 2x2 frames of spriteSheet9.
	snprintf(name, sizeof(name), "frames/ships.%.*s", (int)(strlen(shpfile) - 4), shpfile);
	sprite_frames_load(&shipFrames, name);
	spriteSheet9.frames = &shipFrames;
	if (!pickupFrames.count)
		sprite_frames_load(&pickupFrames, "frames/pickups");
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
	sprite_frames_free(&shipFrames);
}
