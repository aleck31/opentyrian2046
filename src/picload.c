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
#include "hd_assets.h"

#include "file.h"
#include "keyboard.h"
#include "nortsong.h"
#include "opentyr.h"
#include "palette.h"
#include "pcxmast.h"
#include "video.h"

#include <string.h>
#include <stdlib.h>

static RenderImage pictures[PCX_NUM];

static void load_pictures(void)
{
	FILE *file = dir_fopen_die(data_dir(), "tyrian.pic", "rb");
	Uint16 count;
	fread_u16_die(&count, 1, file);
	fread_s32_die(pcxpos, PCX_NUM, file);
	pcxpos[PCX_NUM] = (JE_longint)ftell_eof(file);
	HDBank *bank = hd_bank_open(data_dir(), "tyrian.pic", 4);
	Uint8 pixels[320 * 200], coverage[320 * 200];
	memset(coverage, 1, sizeof(coverage));
	for (unsigned int picture = 0; picture < PCX_NUM; ++picture)
	{
		unsigned int size = pcxpos[picture + 1] - pcxpos[picture];
		Uint8 *buffer = malloc(size), *p = buffer;
		if (!buffer)
			abort();
		efseek(file, pcxpos[picture], SEEK_SET);
		fread_u8_die(buffer, size, file);
		for (int i = 0; i < 320 * 200; )
		{
			int run = 1;
			Uint8 color = *p++;
			if ((color & 192) == 192)
			{
				run = color & 63;
				color = *p++;
			}
			while (run-- && i < 320 * 200)
				pixels[i++] = color;
		}
		render_image_init(&pictures[picture], 320, 200, pixels, coverage);
		hd_bank_apply(bank, 0, picture + 1, &pictures[picture]);
		free(buffer);
	}
	hd_bank_close(bank);
	efclose(file);
}

void JE_loadPic(SDL_Surface *screen, JE_byte PCXnumber, JE_boolean storepal)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	if (!pictures[0].pixels)
		load_pictures();
	if (PCXnumber < 1 || PCXnumber > PCX_NUM)
		return;
	menu_frames_picture(PCXnumber);
	--PCXnumber;
	render_blit(screen, 0, 0, &pictures[PCXnumber], RENDER_COPY, 0, 0, true);
	memcpy(colors, palettes[pcxpal[PCXnumber]], sizeof(colors));
	if (storepal)
		set_palette(colors, 0, 255);
}

#ifdef OPENTYRIAN_DEV_HARNESS
const RenderImage *picture_image(unsigned int number)
{
	if (!pictures[0].pixels)
		load_pictures();
	return number >= 1 && number <= PCX_NUM ? &pictures[number - 1] : NULL;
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
