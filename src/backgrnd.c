#include "hd_assets.h"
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
#include "display_list.h"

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

static void darken_background(RenderTarget target, JE_word neat)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	for (int plane = 0; plane < target.scale * target.scale; ++plane)
		for (int y = 184; y; --y)
		{
			Uint8 *pixel = render_row(target, 184 - y, (target.scale == 2 ? plane >> 1 : 0)) + 24 * target.scale + (plane & 1);
			for (int x = 264; x; --x)
			{
				int left = pixel[-2 * target.scale];
				int above = y == 184 ? 0 : pixel[-target.physical_pitch * target.scale + target.scale];
				*pixel = ((((*pixel & 15) << 4) - (*pixel & 15) + ((((x - neat - y) >> 2) + left + above) & 15)) >> 4) | (*pixel & 240);
				pixel += target.scale;
			}
		}
}

static void replay_darken(const RenderCommand *command, RenderTarget *target, RenderTarget *source)
{
	darken_background(*target, (JE_word)command->args[0]);
}

void JE_darkenBackground(JE_word neat)
{
	const int args[] = { (Sint16)neat };
	// Darkening reads only pixels composed this tick, so it needs no history.
	if (!display_list_record(RENDER_OP_DARKEN, replay_darken, VGAScreen, NULL, args, COUNTOF(args), false, RENDER_BOX_ALL))
		darken_background(render_target(VGAScreen), neat);
}

static RenderImage background_images[3][72];

void background_images_clear(void)
{
	for (unsigned int layer = 0; layer < 3; ++layer)
		for (unsigned int slot = 0; slot < 72; ++slot)
			render_image_free(&background_images[layer][slot]);
}

void background_image_load(unsigned int layer, unsigned int slot, unsigned int tile, const Uint8 *pixels, HDBank *bank)
{
	Uint8 coverage[24 * 28];
	for (unsigned int i = 0; i < sizeof(coverage); ++i)
		coverage[i] = pixels[i] != 0;
	RenderImage *image = &background_images[layer][slot];
	render_image_free(image);
	render_image_init(image, 24, 28, pixels, coverage);
	hd_bank_apply(bank, 0, tile, image);
}

static const RenderImage *background_image(const Uint8 *pixels)
{
	const Uint8 *base[] = { megaData1.shapes[0].sh, megaData2.shapes[0].sh, megaData3.shapes[0].sh };
	const size_t stride[] = { sizeof(megaData1.shapes[0]), sizeof(megaData2.shapes[0]), sizeof(megaData3.shapes[0]) };
	const unsigned int counts[] = { COUNTOF(megaData1.shapes), COUNTOF(megaData2.shapes), COUNTOF(megaData3.shapes) };
	for (unsigned int layer = 0; layer < 3; ++layer)
	{
		uintptr_t offset = (uintptr_t)pixels - (uintptr_t)base[layer];
		if (offset < counts[layer] * stride[layer] && offset % stride[layer] == 0)
		{
			const RenderImage *image = &background_images[layer][offset / stride[layer]];
			return image->pixels ? image : NULL;
		}
	}
	return NULL;
}

static void draw_tile_row(SDL_Surface *surface, int x, int y, Uint8 **map, bool blend)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	RenderTarget target = render_target(surface);
	const RenderImage *images[12];
	for (int tile = 0; tile < 12; ++tile)
	{
		images[tile] = map[tile] ? background_image(map[tile]) : NULL;
		if (images[tile])
			render_blit(surface, x + tile * 24, y, images[tile], blend ? RENDER_BLEND : RENDER_COPY, 0, 0, false);
		else if (map[tile] && display_list_recording())
		{
			// Gameplay maps hold bank tiles or NULL; anything else is an undefined reference into unrelated memory.
			static bool reported;
			if (!reported)
				SDL_Log("Background tile %p is not a loaded bank tile; not drawn", (void *)map[tile]);
			reported = true;
		}
	}
	if (display_list_recording()) return;
	for (int row = 0; row < 28; ++row)
		for (int tile = 0; tile < 12; ++tile)
		{
			if (!map[tile] || images[tile])
				continue;
			const Uint8 *source = map[tile] + row * 24;
			int offset = (y + row) * target.pitch + x + tile * 24, col = 0;
			if (offset < 0) { col = MIN(24, -offset); offset += col; }
			while (col < 24 && offset < target.pitch * target.height)
			{
				int length = MIN(24 - col, target.pitch - offset % target.pitch);
				Uint8 *pixel = render_pixel(target, offset, 0);
				for (int end = col + length; col < end; ++col, pixel += target.scale)
				{
					if (source[col] == 0) continue;
					if (!blend)
						render_store(target, pixel, source[col]);
					else
						for (int dy = 0; dy < target.scale; ++dy)
							for (int dx = 0; dx < target.scale; ++dx)
							{
								Uint8 *p = pixel + dy * target.physical_pitch + dx;
								*p = (source[col] & 240) | (((*p & 15) + (source[col] & 15)) / 2);
							}
				}
				offset += length;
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
	RenderTarget target = render_target(surface);
	render_fill(surface, target.origin.x, target.origin.y, target.width, target.height, 0);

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

static void filter_screen(RenderTarget target, JE_shortint col, JE_shortint int_, bool filtration, bool transparency)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	for (int y = 0; y < 184 * target.scale; ++y)
	{
		Uint8 *pixel = target.pixels + y * target.physical_pitch + 24 * target.scale;
		for (int x = 0; x < 264 * target.scale; ++x, ++pixel)
		{
			if (col != -99 && filtration)
				*pixel = ((Uint8)col << 4) | (*pixel & 15);
			if (int_ != -99 && transparency)
			{
				unsigned int brightness = (*pixel & 15) + int_;
				*pixel = (*pixel & 240) | (brightness >= 31 ? 0 : MIN(brightness, 15));
			}
		}
	}
}

static void replay_filter(const RenderCommand *command, RenderTarget *target, RenderTarget *source)
{
	filter_screen(*target, command->args[0], command->args[1], command->args[2], command->args[3]);
}

void JE_filterScreen(JE_shortint col, JE_shortint int_)
{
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
	
	const int args[] = { col, int_, filtrationAvail, explosionTransparent };
	if (!display_list_record(RENDER_OP_FILTER, replay_filter, VGAScreen, NULL, args, COUNTOF(args), false, RENDER_BOX_ALL))
		filter_screen(render_target(VGAScreen), col, int_, filtrationAvail, explosionTransparent);
}

void JE_checkSmoothies(void)
{
	anySmoothies = (processorType > 2 && (smoothies[1-1] || smoothies[2-1])) || (processorType > 1 && (smoothies[3-1] || smoothies[4-1] || smoothies[5-1]));
}

static inline Uint8 *shifted_pixel(RenderTarget target, int y, int x, int plane)
{
	if (x < 0) { --y; x += target.pitch; }
	else if (x >= target.pitch) { ++y; x -= target.pitch; }
	return render_row(target, y, target.scale == 2 ? plane >> 1 : 0) + x * target.scale + (plane & 1);
}

static void wave_filter(RenderTarget dst, RenderTarget src, bool lava, Uint8 water_hue)
{
	assert(dst.scale == src.scale && dst.pitch == src.pitch);
	// Each subpixel plane retains the logical phase and reverse traversal.
	for (int plane = 0; plane < dst.scale * dst.scale; ++plane)
	{
		int w = 320 * 185 - 1;
		for (int y = 184; y >= 0; --y)
		{
			Uint8 *drow = render_row(dst, y, (dst.scale == 2 ? plane >> 1 : 0)) + (plane & 1);
			Uint8 *srow = render_row(src, y, (src.scale == 2 ? plane >> 1 : 0)) + (plane & 1);
			for (int x = 319; x >= 0; x -= 8)
			{
				int waver = lava ? abs(((w >> 9) & 15) - 8) - 1 : abs(((w >> 10) & 7) - 4) - 1;
				w -= 8;
				for (int i = 0; i < 8; ++i)
				{
					int offset = y * dst.pitch + x - i;
					int source_offset = y * src.pitch + x - i;
					Uint8 *pixel = drow + (x - i) * dst.scale;
					Uint8 original = srow[(x - i) * src.scale];
					int shifted_x = x - i + waver;
					Uint8 *below = shifted_pixel(dst, y + 1, shifted_x, plane);
					if (lava)
					{
						Uint8 value = 0;
						if (source_offset + waver >= 0)
							value += (*shifted_pixel(src, y, shifted_x, plane) & 15) * 2;
						value += *below & 15;
						if (offset + waver - dst.pitch >= 0)
							value += *shifted_pixel(dst, y - 1, shifted_x, plane) & 15;
						*pixel = value / 4 | 112;
					}
					else if ((original & 48) == 0)
						*pixel = original;
					else
						*pixel = (((original & 15) + (*below & 15)) / 2) | (water_hue << 4);
				}
			}
		}
	}
}

static void replay_wave(const RenderCommand *command, RenderTarget *target, RenderTarget *source)
{
	wave_filter(*target, *source, command->args[0], command->args[1]);
}

void lava_filter(SDL_Surface *dst, SDL_Surface *src)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	const int args[] = { true, smoothie_data[1] };
	if (!display_list_record(RENDER_OP_WAVE, replay_wave, dst, src, args, COUNTOF(args), true, RENDER_BOX_ALL))
		wave_filter(render_target(dst), render_target(src), true, smoothie_data[1]);
}

void water_filter(SDL_Surface *dst, SDL_Surface *src)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	const int args[] = { false, smoothie_data[1] };
	if (!display_list_record(RENDER_OP_WAVE, replay_wave, dst, src, args, COUNTOF(args), true, RENDER_BOX_ALL))
		wave_filter(render_target(dst), render_target(src), false, smoothie_data[1]);
}

static void temporal_blur(RenderTarget dst, RenderTarget src, bool ice)
{
	assert(dst.scale == src.scale);
	for (int y = 0; y < 184 * dst.scale; ++y)
	{
		Uint8 *pixel = dst.pixels + y * dst.physical_pitch;
		const Uint8 *original = src.pixels + y * src.physical_pitch;
		for (int x = 0; x < 320 * dst.scale; ++x, ++pixel, ++original)
			{
				*pixel = (((*original & 15) + (*pixel & 15)) / 2) | (ice ? 128 : *original & 240);
			}
	}
}

static void replay_blur(const RenderCommand *command, RenderTarget *target, RenderTarget *source)
{
	temporal_blur(*target, *source, command->args[0]);
}

void iced_blur_filter(SDL_Surface *dst, SDL_Surface *src)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	const int args[] = { true };
	if (!display_list_record(RENDER_OP_BLUR, replay_blur, dst, src, args, COUNTOF(args), true, RENDER_BOX_ALL))
		temporal_blur(render_target(dst), render_target(src), true);
}

void blur_filter(SDL_Surface *dst, SDL_Surface *src)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	const int args[] = { false };
	if (!display_list_record(RENDER_OP_BLUR, replay_blur, dst, src, args, COUNTOF(args), true, RENDER_BOX_ALL))
		temporal_blur(render_target(dst), render_target(src), false);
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
	const int pitch = CLASSIC_UI_WIDTH;
	for (int i = MAX_STARS-1; i >= 0; --i)
	{
		starfield_stars[i].position = mt_rand() % 320 + mt_rand() % 200 * pitch;
		starfield_stars[i].speed = mt_rand() % 3 + 2;
		starfield_stars[i].color = mt_rand() % 16 + STARFIELD_HUE;
	}
}

static void draw_star_pixel(RenderTarget target, int x, int y, Uint8 color)
{
	if (!render_point_visible(target, x, y))
		return;
	Uint8 *base = render_xy(target, x, y);
	for (int dy = 0; dy < target.scale; ++dy)
		for (int dx = 0; dx < target.scale; ++dx)
		{
			Uint8 *pixel = base + dy * target.physical_pitch + dx;
			if (*pixel == 0) *pixel = color;
		}
}

static void replay_star_pixel(const RenderCommand *command, RenderTarget *target, RenderTarget *source)
{
	draw_star_pixel(*target, command->args[0], command->args[1], command->args[2]);
}

void update_and_draw_starfield(SDL_Surface* surface, int move_speed)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	RenderTarget target = render_target(surface);

	for (int i = MAX_STARS-1; i >= 0; --i)
	{
		StarfieldStar* star = &starfield_stars[i];

		star->position += (star->speed + move_speed) * CLASSIC_UI_WIDTH;

		bool visible = star->position < 177 * CLASSIC_UI_WIDTH;
		if (visible || display_list_recording())
		{
			int offsets[] = { 0, 1, -1, CLASSIC_UI_WIDTH, -CLASSIC_UI_WIDTH };
			for (int n = 0; n < 5; ++n)
			{
				if (n && star->color - 4 < STARFIELD_HUE) break;
				if ((n == 2 && star->position == 0) || (n == 4 && star->position < CLASSIC_UI_WIDTH)) continue;
				int offset = star->position + offsets[n];
				const int args[] = { offset % CLASSIC_UI_WIDTH, offset / CLASSIC_UI_WIDTH, star->color - (n ? 4 : 0) };
				display_list_classic_visible(visible);
				if (!display_list_record(RENDER_OP_STAR, replay_star_pixel, surface, NULL, args, COUNTOF(args), false, (RenderBox){ args[0], args[1], args[0] + 1, args[1] + 1 }) && visible)
					draw_star_pixel(target, args[0], args[1], args[2]);
				display_list_classic_visible(true);
			}
		}
	}
}
