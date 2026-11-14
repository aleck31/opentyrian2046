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
#ifndef EDITSHIP_H
#define EDITSHIP_H

#include "opentyr.h"
#include "sprite.h"

// TODO: replace with less opaque type
typedef JE_byte JE_ShipsType[154]; /* [1..154] */

extern JE_boolean extraAvail;
extern JE_ShipsType extraShips;
extern Sprite2_array extraShapes;

// Where a custom ship goes: on Android the app's external files directory, where a file manager or USB can put it;
// elsewhere the user directory. NULL when Android has no external storage.
const char *custom_ship_directory(void);
// Loads a user's custom ship (newsh$.shp); extraAvail says whether one loaded.
void JE_loadExtraShapes(void);

#endif /* EDITSHIP_H */
