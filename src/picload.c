#include "diagnostics.h"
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
#include "picload.h"

#include "file.h"
#include "keyboard.h"
#include "nortsong.h"
#include "opentyr.h"
#include "palette.h"
#include "pcxmast.h"
#include "video.h"

#include <string.h>
#include <stdlib.h>

void JE_loadPic(SDL_Surface *screen, JE_byte PCXnumber, JE_boolean storepal)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	PCXnumber--;
	FILE *f = dir_fopen_die(data_dir(), "tyrian.pic", "rb");

	static bool first = true;
	if (first)
	{
		first = false;

		Uint16 temp;
		fread_u16_die(&temp, 1, f);

		fread_s32_die(pcxpos, PCX_NUM, f);
		pcxpos[PCX_NUM] = (JE_longint)ftell_eof(f);
	}

	unsigned int size = pcxpos[PCXnumber + 1] - pcxpos[PCXnumber];
	Uint8 *buffer = malloc(size);

	efseek(f, pcxpos[PCXnumber], SEEK_SET);
	fread_u8_die(buffer, size, f);
    efclose(f);

	Uint8 *p = buffer;
	RenderTarget target = render_target(screen);
	for (int i = 0; i < 320 * 200; )
	{
		int count = 1;
		Uint8 color = *p++;
		if ((color & 192) == 192)
		{
			count = color & 63;
			color = *p++;
		}
		while (count--)
		{
			render_put(target, (i / 320) * target.pitch + i % 320, color);
			++i;
		}
	}

	free(buffer);

	memcpy(colors, palettes[pcxpal[PCXnumber]], sizeof(colors));

	if (storepal)
		set_palette(colors, 0, 255);
}

void JE_transitionPic(SDL_Surface *screen, SDL_Surface *previous, JE_byte number, char kind)
{
	render_copy_all(previous, screen);
	JE_loadPic(screen, number, false);
	RenderTarget target = render_target(screen);
	SDL_Surface *picture = render_create_target(320, 200, target.scale);
	render_copy_all(picture, screen);
	service_SDL_events(true);
	for (int amount = 0; amount < (kind == 'R' ? 319 : 200); ++amount)
		if (!newkey)
		{
			setDelay(1);
			render_wipe_step(screen, previous, picture, kind, amount);
			JE_showVGA();
			service_wait_delay();
		}
	render_copy_all(screen, picture);
	SDL_DestroySurface(picture);
}
