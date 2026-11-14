#include "diagnostics.h"
#include "menu_frames.h"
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
#include "pack.h"
#include "keyboard.h"
#include "nortsong.h"
#include "opentyr.h"
#include "palette.h"
#include "pcxmast.h"
#include "video.h"

#include <string.h>
#include <stdlib.h>

static RenderImage pictures[PCX_NUM];

// Picture `number` (from 1), bound from the pack on first use and kept.
static const RenderImage *picture(unsigned int number)
{
	RenderImage *image = &pictures[number - 1];
	if (!image->pixels)
	{
		char name[24];
		PackBank bank;
		PackImage record;
		snprintf(name, sizeof(name), "img/tyrian.pic#%u", number);
		if (!pack_bank(name, &bank) || !pack_image(&bank, 0, number, &record))
			pack_fail("a picture is missing");
		pack_image_bind(image, &bank, &record);
	}
	return image;
}

void JE_loadPic(SDL_Surface *screen, JE_byte PCXnumber, JE_boolean storepal)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	if (PCXnumber < 1 || PCXnumber > PCX_NUM)
		return;
	menu_frames_picture(PCXnumber);
	render_blit(screen, 0, 0, picture(PCXnumber), RENDER_COPY, 0, 0, true);
	memcpy(colors, palettes[pcxpal[PCXnumber - 1]], sizeof(colors));
	if (storepal)
		set_palette(colors, 0, 255);
}

#ifdef OPENTYRIAN_DEV_HARNESS
const RenderImage *picture_image(unsigned int number)
{
	return number >= 1 && number <= PCX_NUM ? picture(number) : NULL;
}
#endif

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
