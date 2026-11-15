/*
 * OpenTyrian: A modern cross-platform port of Tyrian
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the
 * GNU General Public License as published by the Free Software Foundation; either version 2 of the
 * License, or (at your option) any later version.
 */
#include "pickup_contact.h"

#include "varz.h"

#include <stdlib.h>

// An image and the logical position of its top-left corner
typedef struct { const RenderImage *image; int x, y; } Piece;
typedef struct { Piece pieces[9]; unsigned int count; } Shape;

static void add_image(Shape *shape, const RenderImage *image, int x, int y)
{
	if (shape->count < COUNTOF(shape->pieces))
		shape->pieces[shape->count++] = (Piece){ image, x, y };
}

static void add_cell(Shape *shape, const Sprite2_array *sheet, unsigned int index, int x, int y)
{
	if (index >= 1 && index <= sheet->count)
		add_image(shape, &sheet->images[index - 1], x, y);
}

// As blit_sprite2x2 draws: the sheet's frame for the block, else its four cells
static void add_block(Shape *shape, const Sprite2_array *sheet, unsigned int index, int x, int y)
{
	const SpriteFrame *frame = sprite_frame(sheet->frames, index, 2);
	if (frame)
	{
		add_image(shape, &frame->image, x + frame->dx, y + frame->dy);
		return;
	}
	add_cell(shape, sheet, index, x, y);
	add_cell(shape, sheet, index + 1, x + 12, y);
	add_cell(shape, sheet, index + 19, x, y + 14);
	add_cell(shape, sheet, index + 20, x + 12, y + 14);
}

// As JE_playerMovement draws the ship: the Dragonwing's and the Nort ship's halves, the Nort ship's thruster cell
static void ship_shape(const Player *player, Shape *shape)
{
	const Sprite2_array *sheet = player->ship_sheet;
	const int x = player->x, y = player->y, frame = player->ship_frame;
	if (player->ship_graphic == 0)
	{
		add_block(shape, sheet, frame + 13, x - 17, y - 7);
		add_block(shape, sheet, frame + 51, x + 7, y - 7);
	}
	else if (player->ship_graphic == 1)
	{
		add_block(shape, sheet, 220, x - 17, y - 7);
		add_block(shape, sheet, 222, x + 7, y - 7);
		if (frame == 5 || frame == 3)
			add_cell(shape, sheet, frame == 5 ? 40 : 39, x - 17, y + 7);
		else if (frame == -1 || frame == -3)
			add_cell(shape, sheet, frame == -1 ? 58 : 59, x + 19, y + 7);
	}
	else
		add_block(shape, sheet, frame, x - 5, y - 7);
}

const SpriteFrame *enemy_pickup_piece(unsigned int i, int cycle)
{
	return enemy[i].sprite2s == &spriteSheet11 ? sprite_frame(&pickupFrames, enemy[i].egr[cycle - 1], enemy[i].size == 1 ? 2 : 1) : NULL;
}

// As JE_drawEnemy draws the item's simulated frame
static void item_shape(unsigned int i, Shape *shape)
{
	const struct JE_SingleEnemyType *e = &enemy[i];
	const int cycle = e->enemycycle;
	if (e->sprite2s == NULL || cycle < 1 || cycle > (int)COUNTOF(e->egr) || e->egr[cycle - 1] == 999)
		return;
	const int x = e->ex + e->mapoffset, y = e->ey;
	const SpriteFrame *piece = enemy_pickup_piece(i, cycle);
	if (piece)
		add_image(shape, &piece->image, x + piece->dx, y + piece->dy);
	else if (e->size == 1)
	{
		add_cell(shape, e->sprite2s, e->egr[cycle - 1], x - 6, y - 7);
		add_cell(shape, e->sprite2s, e->egr[cycle - 1] + 1, x + 6, y - 7);
		add_cell(shape, e->sprite2s, e->egr[cycle - 1] + 19, x - 6, y + 7);
		add_cell(shape, e->sprite2s, e->egr[cycle - 1] + 20, x + 6, y + 7);
	}
	else
		add_cell(shape, e->sprite2s, e->egr[cycle - 1], x, y);
}

// The coverage plane a density-2 draw uses: HD where the image has it
static const Uint8 *coverage(const RenderImage *image)
{
	return (image->hd_pixels ? image->hd_pixels : image->pixels) + (size_t)image->width * image->height;
}

static bool pieces_touch(const RenderImage *a, int ax, int ay, const RenderImage *b, int bx, int by)
{
	// Physical pixels: planes are 2x their logical size.
	ax *= 2, ay *= 2, bx *= 2, by *= 2;
	const int x0 = MAX(ax, bx), x1 = MIN(ax + a->width, bx + b->width);
	const int y0 = MAX(ay, by), y1 = MIN(ay + a->height, by + b->height);
	const Uint8 *ca = coverage(a), *cb = coverage(b);
	for (int y = y0; y < y1; ++y)
		for (int x = x0; x < x1; ++x)
			if (ca[(size_t)(y - ay) * a->width + x - ax] && cb[(size_t)(y - by) * b->width + x - bx])
				return true;
	return false;
}

bool pickup_touches_ship(const Player *this_player, unsigned int i)
{
	Shape ship = { .count = 0 }, item = { .count = 0 };
	if (this_player->ship_sheet)
		ship_shape(this_player, &ship);
	item_shape(i, &item);
	// An item not drawn yet (its first frame comes at the next draw) isn't on screen to touch.
	if (enemy[i].enemycycle == 0)
		return false;
	if (ship.count == 0 || item.count == 0)
		return abs(this_player->x - (enemy[i].ex + enemy[i].mapoffset)) < 12 && abs(this_player->y - enemy[i].ey) < 14;

	for (unsigned int s = 0; s < ship.count; ++s)
		for (unsigned int t = 0; t < item.count; ++t)
			if (pieces_touch(ship.pieces[s].image, ship.pieces[s].x, ship.pieces[s].y, item.pieces[t].image, item.pieces[t].x, item.pieces[t].y))
				return true;
	return false;
}

