/*
 * OpenTyrian: A modern cross-platform port of Tyrian
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the
 * GNU General Public License as published by the Free Software Foundation; either version 2 of the
 * License, or (at your option) any later version.
 */
#ifndef PICKUP_CONTACT_H
#define PICKUP_CONTACT_H

#include "player.h"
#include "sprite.h"

// The cash piece (pickupFrames) drawn for enemy i's frame `cycle` in place of its cells, or NULL.
const SpriteFrame *enemy_pickup_piece(unsigned int i, int cycle);

/* Whether score item i touches the player's ship on screen: some pixel of the item's frame as drawn this tick (the
 * spin phase of a coin, the cash piece in place of its cells) covers a pixel of the ship's frame as last drawn. Both
 * use the density-2 coverage the game draws, from the pack every peer runs, and positions and frames from the
 * simulation; glows draw separately and aren't coverage. Without a drawn ship or item frame, the item's centre must be
 * inside the ship's 24x28 box, the original rule. */
bool pickup_touches_ship(const Player *this_player, unsigned int i);

#endif
