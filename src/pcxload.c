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
#include "pcxload.h"

#include "file.h"
#include "pack.h"
#include "opentyr.h"
#include "palette.h"
#include "menu_frames.h"
#include "video.h"

#include <string.h>

void JE_loadPCX(const char *file) // this is only meant to load tshp2.pcx
{
	menu_frames_clear();
	char name[40];
	PackBank bank;
	PackImage record;
	snprintf(name, sizeof(name), "img/%s", file);
	if (!pack_bank(name, &bank) || !pack_image(&bank, 0, 0, &record))
		pack_fail("a PCX picture is missing");
	// The original's palette, when it has one, is a raw entry beside the image.
	snprintf(name, sizeof(name), "%s.pal", file);
	const PackEntry *palette = pack_find(name, PACK_RAW);
	if (palette)
	{
		size_t size;
		const Uint8 *rgb = pack_bytes(palette, &size);
		if (size != 768)
			pack_fail("a PCX palette is damaged");
		for (int i = 0; i < 256; i++)
			colors[i] = (SDL_Color){ rgb[3 * i], rgb[3 * i + 1], rgb[3 * i + 2], colors[i].a };
	}
	RenderImage image = { 0 };
	pack_image_bind(&image, &bank, &record);
	render_blit(VGAScreen, 0, 0, &image, RENDER_COPY, 0, 0, true);
	render_image_free(&image);
}
