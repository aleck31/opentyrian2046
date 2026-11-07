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
#include "vga256d.h"
#include "display_list.h"

#include "config.h" // For fullscreen stuff
#include "keyboard.h"
#include "opentyr.h"
#include "palette.h"
#include "video.h"

#ifdef WITH_SDL3
#include <SDL3/SDL.h>
#else
#ifdef WITH_SDL
#include <SDL.h>
#else
#include <SDL2/SDL.h>
#endif
#endif

#include <assert.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void replay_pixel(const RenderCommand *command, RenderTarget *target, RenderTarget *source)
{
	JE_pix(target->surface, command->args[0], command->args[1], (JE_byte)command->args[2]);
}

void JE_pix(SDL_Surface *surface, int x, int y, JE_byte c)
{
	const int args[] = { x, y, c };
	if (display_list_record(RENDER_OP_PIXEL, replay_pixel, surface, NULL, args, COUNTOF(args), false, (RenderBox){ x, y, x + 1, y + 1 })) return;
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	RenderTarget target = render_target(surface);
	if (x >= target.origin.x && y >= target.origin.y && x < target.origin.x + target.width && y < target.origin.y + target.height)
		render_store(target, render_xy(target, x, y), c);
}

void JE_pix3(SDL_Surface *surface, int x, int y, JE_byte c)
{
	/* Originally implemented as several direct accesses */
	JE_pix(surface, x, y, c);
	JE_pix(surface, x - 1, y, c);
	JE_pix(surface, x + 1, y, c);
	JE_pix(surface, x, y - 1, c);
	JE_pix(surface, x, y + 1, c);
}

static void replay_rectangle(const RenderCommand *command, RenderTarget *target, RenderTarget *source)
{
	JE_rectangle(target->surface, command->args[0], command->args[1], command->args[2], command->args[3], (Uint8)command->args[4]);
}

void JE_rectangle(SDL_Surface *surface, int a, int b, int c, int d, int color)
{
	const int args[] = { a, b, c, d, color };
	if (display_list_record(RENDER_OP_RECTANGLE, replay_rectangle, surface, NULL, args, COUNTOF(args), false, (RenderBox){ a, b, c + 1, d + 1 })) return;
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	RenderTarget target = render_target(surface);
	if (a < target.origin.x || b < target.origin.y || c >= target.origin.x + target.width || d >= target.origin.y + target.height)
		return;
	render_fill(surface, a, b, c - a + 1, 1, color);
	render_fill(surface, a, d, c - a + 1, 1, color);
	render_fill(surface, a, b + 1, 1, d - b - 1, color);
	render_fill(surface, c, b + 1, 1, d - b - 1, color);
}

void fill_rectangle_xy(SDL_Surface *surface, int x, int y, int x2, int y2, Uint8 color)
{
	render_fill(surface, x, y, x2 - x + 1, y2 - y + 1, color);
}

static void shade_rectangle(SDL_Surface *surface, int a, int b, int c, int d, bool brighten);

static void replay_shade(const RenderCommand *command, RenderTarget *target, RenderTarget *source)
{
	shade_rectangle(target->surface, command->args[0], command->args[1], command->args[2], command->args[3], command->args[4]);
}

static void shade_rectangle(SDL_Surface *surface, int a, int b, int c, int d, bool brighten)
{
	const int args[] = { a, b, c, d, brighten };
	if (display_list_record(RENDER_OP_SHADE, replay_shade, surface, NULL, args, COUNTOF(args), false, (RenderBox){ a, b, c + 1, d + 1 })) return;
	RenderTarget target = render_target(surface);
	if (a < target.origin.x || b < target.origin.y || c >= target.origin.x + target.width || d >= target.origin.y + target.height)
		return;
	a -= target.origin.x; c -= target.origin.x;
	b -= target.origin.y; d -= target.origin.y;
	for (int y = b * target.scale; y < (d + 1) * target.scale; ++y)
		for (int x = a * target.scale; x < (c + 1) * target.scale; ++x)
		{
			Uint8 *pixel = (Uint8 *)surface->pixels + y * surface->pitch + x;
			int brightness = brighten ? MIN((*pixel & 15) + 2, 15) : (*pixel & 15) / 2;
			*pixel = (*pixel & 240) | brightness;
		}
}

void JE_barShade(SDL_Surface *surface, int a, int b, int c, int d)
{
	shade_rectangle(surface, a, b, c, d, false);
}

void JE_barBright(SDL_Surface *surface, int a, int b, int c, int d)
{
	shade_rectangle(surface, a, b, c, d, true);
}

void draw_segmented_gauge(SDL_Surface *surface, int x, int y, Uint8 color, uint segment_width, uint segment_height, uint segment_value, uint value)
{
	assert(segment_width > 0 && segment_height > 0);

	const uint segments = value / segment_value,
	           partial_segment = value % segment_value;

	for (uint i = 0; i < segments; ++i)
	{
		fill_rectangle_wh(surface, x, y, segment_width, segment_height, color + 12);
		x += segment_width + 1;
	}
	if (partial_segment > 0)
		fill_rectangle_wh(surface, x, y, segment_width, segment_height, color + (12 * partial_segment / segment_value));
}
