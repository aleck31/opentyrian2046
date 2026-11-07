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
#include "backgrnd.h"

#include "config.h"
#include "mtrand.h"
#include "opentyr.h"
#include "varz.h"
#include "video.h"

/*Special Background 2 and Background 3*/

/*Back Pos 3*/
JE_word backPos, backPos2, backPos3;
JE_word backMove, backMove2, backMove3;

/*Main Maps*/
JE_word mapX, mapY, mapX2, mapX3, mapY2, mapY3;
JE_byte **mapYPos, **mapY2Pos, **mapY3Pos;
JE_word mapXPos, oldMapXOfs, mapXOfs, mapX2Ofs, mapX2Pos, mapX3Pos, oldMapX3Ofs, mapX3Ofs, tempMapXOfs;
intptr_t mapXbpPos, mapX2bpPos, mapX3bpPos;
JE_byte map1YDelay, map1YDelayMax, map2YDelay, map2YDelayMax;

JE_boolean  anySmoothies;
JE_byte     smoothie_data[9]; /* [1..9] */

void JE_darkenBackground(JE_word neat)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	RenderTarget target = render_target(VGAScreen);
	for (int plane = 0; plane < target.scale * target.scale; ++plane)
		for (int y = 184; y; --y)
			for (int x = 264; x; --x)
			{
				int offset = (184 - y) * target.pitch + 24 + 264 - x;
				Uint8 *pixel = render_pixel(target, offset, plane);
				int left = *render_pixel(target, offset - 2, plane);
				int above = y == 184 ? 0 : *render_pixel(target, offset - (target.pitch - 1), plane);
				*pixel = ((((*pixel & 15) << 4) - (*pixel & 15) + ((((x - neat - y) >> 2) + left + above) & 15)) >> 4) | (*pixel & 240);
			}
}

static void draw_tile_row(SDL_Surface *surface, int x, int y, Uint8 **map, bool blend)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	RenderTarget target = render_target(surface);
	for (int row = 0; row < 28; ++row)
		for (int tile = 0; tile < 12; ++tile)
		{
			if (!map[tile])
				continue;
			const Uint8 *source = map[tile] + row * 24;
			for (int col = 0; col < 24; ++col)
			{
				int offset = (y + row) * target.pitch + x + tile * 24 + col;
				if (offset < 0 || offset >= target.pitch * target.height || source[col] == 0)
					continue;
				for (int plane = 0; plane < target.scale * target.scale; ++plane)
				{
					Uint8 *pixel = render_pixel(target, offset, plane);
					*pixel = blend ? (source[col] & 240) | (((*pixel & 15) + (source[col] & 15)) / 2) : source[col];
				}
			}
		}
}

void blit_background_row(SDL_Surface *surface, int x, int y, Uint8 **map)
{
	draw_tile_row(surface, x, y, map, false);
}

void blit_background_row_blend(SDL_Surface *surface, int x, int y, Uint8 **map)
{
	draw_tile_row(surface, x, y, map, true);
}

void IRATTR draw_background_1(SDL_Surface *surface)
{
#ifdef WITH_SDL3
    SDL_FillSurfaceRect(surface, NULL, 0);
#else
	SDL_FillRect(surface, NULL, 0);
#endif

	Uint8 **map = (Uint8 **)mapYPos + mapXbpPos - 12;
	
	for (int i = -1; i < 7; i++)
	{
		blit_background_row(surface, mapXPos, (i * 28) + backPos, map);
		
		map += 14;
	}
}

void IRATTR draw_background_2(SDL_Surface *surface)
{
	if (map2YDelayMax > 1 && backMove2 < 2)
		backMove2 = (map2YDelay == 1) ? 1 : 0;
	
	if (background2 != 0)
	{
		// water effect combines background 1 and 2 by synchronizing the x coordinate
		int x = smoothies[1] ? mapXPos : mapX2Pos;
		
		Uint8 **map = (Uint8 **)mapY2Pos + (smoothies[1] ? mapXbpPos : mapX2bpPos) - 12;
		
		for (int i = -1; i < 7; i++)
		{
			blit_background_row(surface, x, (i * 28) + backPos2, map);
			
			map += 14;
		}
	}
	
	/*Set Movement of background*/
	if (--map2YDelay == 0)
	{
		map2YDelay = map2YDelayMax;
		
		backPos2 += backMove2;
		
		if (backPos2 >  27)
		{
			backPos2 -= 28;
			mapY2--;
			mapY2Pos -= 14;  /*Map Width*/
		}
	}
}

void IRATTR draw_background_2_blend(SDL_Surface *surface)
{
	if (map2YDelayMax > 1 && backMove2 < 2)
		backMove2 = (map2YDelay == 1) ? 1 : 0;
	
	Uint8 **map = (Uint8 **)mapY2Pos + mapX2bpPos - 12;
	
	for (int i = -1; i < 7; i++)
	{
		blit_background_row_blend(surface, mapX2Pos, (i * 28) + backPos2, map);
		
		map += 14;
	}
	
	/*Set Movement of background*/
	if (--map2YDelay == 0)
	{
		map2YDelay = map2YDelayMax;
		
		backPos2 += backMove2;
		
		if (backPos2 >  27)
		{
			backPos2 -= 28;
			mapY2--;
			mapY2Pos -= 14;  /*Map Width*/
		}
	}
}

void IRATTR draw_background_3(SDL_Surface *surface)
{
	/* Movement of background */
	backPos3 += backMove3;
	
	if (backPos3 > 27)
	{
		backPos3 -= 28;
		mapY3--;
		mapY3Pos -= 15;   /*Map Width*/
	}
	
	Uint8 **map = (Uint8 **)mapY3Pos + mapX3bpPos - 12;
	
	for (int i = -1; i < 7; i++)
	{
		blit_background_row(surface, mapX3Pos, (i * 28) + backPos3, map);
		
		map += 15;
	}
}

void JE_filterScreen(JE_shortint col, JE_shortint int_)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	RenderTarget target = render_target(VGAScreen);
	if (filterFade)
	{
		levelBrightness += levelBrightnessChg;
		if ((filterFadeStart && levelBrightness < -14) || levelBrightness > 14)
		{
			levelBrightnessChg = -levelBrightnessChg;
			filterFadeStart = false;
			levelFilter = levelFilterNew;
		}
		if (!filterFadeStart && levelBrightness == 0)
		{
			filterFade = false;
			levelBrightness = -99;
		}
	}
	
	for (int plane = 0; plane < target.scale * target.scale; ++plane)
		for (int y = 0; y < 184; ++y)
			for (int x = 24; x < 288; ++x)
			{
				Uint8 *pixel = render_pixel(target, y * target.pitch + x, plane);
				if (col != -99 && filtrationAvail)
					*pixel = ((Uint8)col << 4) | (*pixel & 15);
				if (int_ != -99 && explosionTransparent)
				{
					unsigned int brightness = (*pixel & 15) + int_;
					*pixel = (*pixel & 240) | (brightness >= 31 ? 0 : MIN(brightness, 15));
				}
			}
}

void JE_checkSmoothies(void)
{
	anySmoothies = (processorType > 2 && (smoothies[1-1] || smoothies[2-1])) || (processorType > 1 && (smoothies[3-1] || smoothies[4-1] || smoothies[5-1]));
}

static void wave_filter(SDL_Surface *destination, SDL_Surface *source, bool lava)
{
	RenderTarget dst = render_target(destination), src = render_target(source);
	// Each subpixel plane retains the logical phase and reverse traversal.
	for (int plane = 0; plane < dst.scale * dst.scale; ++plane)
	{
		int w = 320 * 185 - 1;
		for (int y = 184; y >= 0; --y)
			for (int x = 319; x >= 0; x -= 8)
			{
				int waver = lava ? abs(((w >> 9) & 15) - 8) - 1 : abs(((w >> 10) & 7) - 4) - 1;
				w -= 8;
				for (int i = 0; i < 8; ++i)
				{
					int offset = y * dst.pitch + x - i;
					int source_offset = y * src.pitch + x - i;
					Uint8 *pixel = render_pixel(dst, offset, plane);
					Uint8 original = *render_pixel(src, source_offset, plane);
					if (lava)
					{
						Uint8 value = 0;
						if (source_offset + waver >= 0)
							value += (*render_pixel(src, source_offset + waver, plane) & 15) * 2;
						value += *render_pixel(dst, offset + waver + dst.pitch, plane) & 15;
						if (offset + waver - dst.pitch >= 0)
							value += *render_pixel(dst, offset + waver - dst.pitch, plane) & 15;
						*pixel = value / 4 | 112;
					}
					else if ((original & 48) == 0)
						*pixel = original;
					else
						*pixel = (((original & 15) + (*render_pixel(dst, offset + waver + dst.pitch, plane) & 15)) / 2) | (smoothie_data[1] << 4);
				}
			}
	}
}

void lava_filter(SDL_Surface *dst, SDL_Surface *src)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	wave_filter(dst, src, true);
}

void water_filter(SDL_Surface *dst, SDL_Surface *src)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	wave_filter(dst, src, false);
}

static void temporal_blur(SDL_Surface *destination, SDL_Surface *source, bool ice)
{
	RenderTarget dst = render_target(destination), src = render_target(source);
	for (int plane = 0; plane < dst.scale * dst.scale; ++plane)
		for (int y = 0; y < 184; ++y)
			for (int x = 0; x < 320; ++x)
			{
				Uint8 *pixel = render_pixel(dst, y * dst.pitch + x, plane);
				Uint8 original = *render_pixel(src, y * src.pitch + x, plane);
				*pixel = (((original & 15) + (*pixel & 15)) / 2) | (ice ? 128 : original & 240);
			}
}

void iced_blur_filter(SDL_Surface *dst, SDL_Surface *src)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	temporal_blur(dst, src, true);
}

void blur_filter(SDL_Surface *dst, SDL_Surface *src)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	temporal_blur(dst, src, false);
}

/* Background Starfield */
typedef struct
{
	Uint8 color;
	JE_word position; // relies on overflow wrap-around
	int speed;
} StarfieldStar;

#define MAX_STARS 100
#define STARFIELD_HUE 0x90
static EXTATTR StarfieldStar starfield_stars[MAX_STARS];
int starfield_speed;

void initialize_starfield(void)
{
	for (int i = MAX_STARS-1; i >= 0; --i)
	{
		starfield_stars[i].position = mt_rand() % 320 + mt_rand() % 200 * render_target(VGAScreen).pitch;
		starfield_stars[i].speed = mt_rand() % 3 + 2;
		starfield_stars[i].color = mt_rand() % 16 + STARFIELD_HUE;
	}
}

void update_and_draw_starfield(SDL_Surface* surface, int move_speed)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	RenderTarget target = render_target(surface);

	for (int i = MAX_STARS-1; i >= 0; --i)
	{
		StarfieldStar* star = &starfield_stars[i];

		star->position += (star->speed + move_speed) * target.pitch;

		if (star->position < 177 * target.pitch)
		{
			for (int plane = 0; plane < target.scale * target.scale; ++plane)
			{
				int offsets[] = { 0, 1, -1, target.pitch, -target.pitch };
				for (int n = 0; n < 5; ++n)
				{
					if (n && star->color - 4 < STARFIELD_HUE)
						break;
					if ((n == 2 && star->position == 0) || (n == 4 && star->position < target.pitch))
						continue;
					Uint8 *pixel = render_pixel(target, star->position + offsets[n], plane);
					if (*pixel == 0)
						*pixel = star->color - (n ? 4 : 0);
				}
			}
		}
	}
}
