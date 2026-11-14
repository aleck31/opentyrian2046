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
#include "editship.h"

#include "config.h"
#include "digest.h"
#include "file.h"
#include "opentyr.h"
#include "pack.h"

#include <stdlib.h>
#include <string.h>

#define SAS (sizeof(JE_ShipsType) - 4)

const JE_byte extraCryptKey[10] = { 58, 23, 16, 192, 254, 82, 113, 147, 62, 99 };

JE_boolean extraAvail;
JE_ShipsType extraShips;
Sprite2_array extraShapes;

static bool decrypt_ships(void)
{
	JE_boolean correct = true;
	JE_ShipsType s2;
	JE_byte y;
	
	for (int x = SAS - 1; x >= 0; x--)
	{
		s2[x] = extraShips[x] ^ extraCryptKey[(x + 1) % 10];
		if (x > 0)
			s2[x] ^= extraShips[x - 1];
	}  /*  <= Key Decryption Test (Reversed key) */
	
	y = 0;
	for (uint x = 0; x < SAS; x++)
		y += s2[x];
	if (extraShips[SAS + 0] != y)
		correct = false;
	
	y = 0;
	for (uint x = 0; x < SAS; x++)
		y -= s2[x];
	if (extraShips[SAS + 1] != y)
		correct = false;
	
	y = 1;
	for (uint x = 0; x < SAS; x++)
		y = y * s2[x] + 1;
	if (extraShips[SAS + 2] != y)
		correct = false;
	
	y = 0;
	for (uint x = 0; x < SAS; x++)
		y ^= s2[x];
	if (extraShips[SAS + 3] != y)
		correct = false;
	
	if (correct)
		memcpy(extraShips, s2, sizeof(extraShips));
	return correct;
}

const char *custom_ship_directory(void)
{
#if defined(ANDROID) || defined(__ANDROID__)
	return SDL_GetAndroidExternalStoragePath();
#else
	return get_user_directory();
#endif
}

// A custom ship is a user's newsh$.shp: a Sprite2 sheet followed by the encrypted ship records.
void JE_loadExtraShapes(void)
{
	const char *directory = custom_ship_directory();
	extraAvail = false;
	free_sprite2s(&extraShapes);
	FILE *f = directory ? dir_fopen(directory, "newsh$.shp", "rb") : NULL;
	if (!f)
		return;
	Uint8 *data = NULL;
	long size = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
	if (size > (long)sizeof(extraShips) && size <= 1024 * 1024 && fseek(f, 0, SEEK_SET) == 0 && (data = malloc(size)))
	{
		if (fread(data, 1, size, f) == (size_t)size)
		{
			const size_t sheet = size - sizeof(extraShips);
			memcpy(extraShips, data + sheet, sizeof(extraShips));
			// The shipped sheet itself binds the pack's cells, HD planes included; any other draws its own pixels.
			Uint8 digest[32];
			Digest hash;
			digest_init(&hash, 256);
			digest_update(&hash, data, size);
			digest_final(&hash, digest);
			PackBank shipped;
			bool decoded;
			if (pack_bank("img/newsh$.shp", &shipped) && !memcmp(digest, shipped.identity, 32))
			{
				JE_loadCompShapes(&extraShapes, '$');
				decoded = true;
			}
			else
				decoded = sprite2_decode(&extraShapes, data, sheet);
			extraAvail = decoded && extraShapes.count && decrypt_ships();
			if (!extraAvail)
				free_sprite2s(&extraShapes);
		}
	}
	if (extraAvail)
		SDL_Log("Custom ship %s/newsh$.shp: %u cells", directory, extraShapes.count);
	else
		SDL_Log("Custom ship %s/newsh$.shp is not a valid ship file; ignored", directory);
	free(data);
	fclose(f);
}
