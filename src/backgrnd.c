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
#include "raster_kernels.h"
#include "display_list.h"
#include "map_edges.h"

#include "config.h"
#include "mtrand.h"
#include "opentyr.h"
#include "varz.h"
#include "view.h"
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

static inline Uint8 *world_pixel(RenderTarget target, int x, int y, int plane)
{
	return render_row(target, y - target.origin.y, target.scale == 2 ? plane >> 1 : 0) + (x - target.origin.x) * target.scale + (plane & 1);
}

#ifdef OPENTYRIAN_DEV_HARNESS
static void darken_background_reference(RenderTarget target, JE_word neat)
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

// The darkening recurrence over `area`, top-down and left to right, with its phase counted from the classic crop's bottom-right.
static void darken_pass_reference(RenderTarget target, JE_word neat, SDL_Rect area, const SDL_Rect *skip)
{
	const SDL_Rect crop = RENDER_CLASSIC_VIEW;
	for (int plane = 0; plane < target.scale * target.scale; ++plane)
		for (int wy = area.y; wy < area.y + area.h; ++wy)
		{
			const int y = crop.y + crop.h - wy;
			Uint8 *pixel = world_pixel(target, area.x, wy, plane);
			for (int wx = area.x; wx < area.x + area.w; ++wx, pixel += target.scale)
			{
				if (skip && wx >= skip->x && wx < skip->x + skip->w && wy >= skip->y && wy < skip->y + skip->h)
					continue;
				const int x = crop.x + crop.w - wx;
				int left = pixel[-2 * target.scale];
				int above = wy == area.y ? 0 : pixel[-target.physical_pitch * target.scale + target.scale];
				*pixel = ((((*pixel & 15) << 4) - (*pixel & 15) + ((((x - neat - y) >> 2) + left + above) & 15)) >> 4) | (*pixel & 240);
			}
		}
}
#endif

static void darken_span(RenderTarget target, JE_word neat, int plane, int y, int x, int count, int top)
{
	if (count <= 0) return;
	const SDL_Rect crop = RENDER_CLASSIC_VIEW;
	Uint8 *pixel = world_pixel(target, x, y, plane);
	const Uint8 *above = y == top ? NULL : pixel - target.physical_pitch * target.scale + target.scale;
	const int phase = crop.x + crop.w - x - neat - (crop.y + crop.h - y);
	raster_darken_row(pixel, above, count, target.scale, phase);
}

static void darken_area(RenderTarget target, JE_word neat, SDL_Rect area, const SDL_Rect *skip)
{
	for (int vertical = 0; vertical < target.scale; ++vertical)
		for (int y = area.y; y < area.y + area.h; ++y)
		{
			const int plane = target.scale == 2 ? vertical * 2 : 0;
			if (skip && y >= skip->y && y < skip->y + skip->h)
			{
				darken_span(target, neat, plane, y, area.x, MIN(skip->x, area.x + area.w) - area.x, area.y);
				const int right = MAX(area.x, skip->x + skip->w);
				darken_span(target, neat, plane, y, right, area.x + area.w - right, area.y);
			}
			else darken_span(target, neat, plane, y, area.x, area.w, area.y);
		}
}

static void darken_target(RenderTarget target, JE_word neat, bool accelerated)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	const SDL_Rect crop = RENDER_CLASSIC_VIEW;
	const SDL_Rect area = { target.origin.x + 2, target.origin.y, target.width - 2, target.height };
#ifdef OPENTYRIAN_DEV_HARNESS
	if (!accelerated)
	{
		if (target.camera)
		{
			darken_pass_reference(target, neat, crop, NULL);
			darken_pass_reference(target, neat, area, &crop);
		}
		else darken_background_reference(target, neat);
		return;
	}
#endif
	// The classic crop completes before the surrounding world's ordered recurrence.
	darken_area(target, neat, crop, NULL);
	if (target.camera) darken_area(target, neat, area, &crop);
}

static void replay_darken(const RenderCommand *command, RenderTarget *target, RenderTarget *source)
{
	darken_target(*target, (JE_word)command->args[0], true);
}

#ifdef OPENTYRIAN_DEV_HARNESS
void backgrnd_test_darken(SDL_Surface *surface, JE_word neat, bool accelerated)
{
	darken_target(render_target(surface), neat, accelerated);
}
#endif

void JE_darkenBackground(JE_word neat)
{
	const int args[] = { (Sint16)neat };
	// Darkening reads only pixels composed this tick, so it needs no history.
	if (!display_list_record(RENDER_OP_DARKEN, replay_darken, VGAScreen, NULL, args, COUNTOF(args), false, RENDER_BOX_ALL))
	{
		const RenderCommand command = { .args = { (Sint16)neat } };
		replay_darken(&command, render_target_ref(VGAScreen), NULL);
	}
}

static RenderImage background_images[3][72], background_mirrors[3][72];

void background_images_clear(void)
{
	for (unsigned int layer = 0; layer < 3; ++layer)
		for (unsigned int slot = 0; slot < 72; ++slot)
		{
			render_image_free(&background_images[layer][slot]);
			render_image_free(&background_mirrors[layer][slot]);
		}
}

// Edge cells with the mirror bit draw the tile reversed; mirrors are built on first use for the loaded bank.
static const RenderImage *background_image_mirrored(const RenderImage *image)
{
	RenderImage *mirror = &background_mirrors[0][0] + (image - &background_images[0][0]);
	if (!mirror->pixels)
		render_image_mirror(mirror, image);
	return mirror;
}

void background_image_load(unsigned int layer, unsigned int slot, unsigned int tile, const Uint8 *pixels, HDBank *bank)
{
	Uint8 coverage[24 * 28];
	for (unsigned int i = 0; i < sizeof(coverage); ++i)
		coverage[i] = pixels[i] != 0;
	RenderImage *image = &background_images[layer][slot];
	render_image_free(image);
	render_image_free(&background_mirrors[layer][slot]);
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

static int floor_div(int a, int b)
{
	return a / b - (a % b != 0 && (a < 0) != (b < 0));
}

typedef struct
{
	Uint8 **base;
	int columns, rows;
} MapLayer;

static MapLayer map_layer(int layer)
{
	switch (layer)
	{
	case 0: return (MapLayer){ &megaData1.mainmap[0][0], 14, 300 };
	case 1: return (MapLayer){ &megaData2.mainmap[0][0], 14, 600 };
	default: return (MapLayer){ &megaData3.mainmap[0][0], 15, 600 };
	}
}

// The layer's tile at a logical map cell; cells outside the authored map come from the level's edge columns.
static Uint8 *logical_cell(int layer, int row, int col, bool *mirror)
{
	const MapLayer map = map_layer(layer);
	return map_edges_cell(layer, row, col, map.base, map.columns, map.rows, mirror);
}

// World rows and columns the camera needs from a layer: the view, the wave filter's reach, and the flip smoothie's mirror.
static SDL_Rect layer_rect(RenderTarget target)
{
	const SDL_Rect view = render_context.view, crop = RENDER_CLASSIC_VIEW;
	int top = view.y, bottom = view.y + view.h;
	if (starShowVGASpecialCode == 1)
		bottom = MAX(bottom, 2 * crop.y + crop.h - view.y);
	const int left = MAX(target.origin.x, view.x - 8), right = MIN(target.origin.x + target.width, view.x + view.w + 8);
	top = MAX(target.origin.y, top);
	bottom = MIN(target.origin.y + target.height, bottom);
	return (SDL_Rect){ left, top, right - left, bottom - top };
}

/* Draws one layer from the pointer walk `map_pos + bp - 12` at x_pos. Classic targets draw the original 12x8 walk. On a camera,
 * cells the classic walk draws inside the classic crop come from that walk, pointer shifts included, so the crop is unchanged;
 * every other cell comes from the logical map position the tile occupies, which reaches the edge columns. */
static void draw_layer(SDL_Surface *surface, int layer, int x_pos, JE_byte **map_pos, int bp, int back_pos, bool blend)
{
	const MapLayer map = map_layer(layer);
	Uint8 **walk = (Uint8 **)map_pos + bp - 12;
	const RenderTarget target = render_target(surface);
	if (!target.camera)
	{
		for (int i = -1; i < 7; i++)
		{
			draw_tile_row(surface, x_pos, (i * 28) + back_pos, walk, blend);
			walk += map.columns;
		}
		return;
	}
	const int w = map.columns, p = (int)((Uint8 **)map_pos - map.base) + 1;
	int mapy = floor_div(p, w), shift = p - mapy * w;
	if (shift > w / 2)
	{
		++mapy;
		shift -= w;
	}
	const SDL_Rect area = layer_rect(target), crop = RENDER_CLASSIC_VIEW;
	for (int i = floor_div(area.y - back_pos, 28); i * 28 + back_pos < area.y + area.h; ++i)
	{
		const int y = i * 28 + back_pos;
		for (int t = floor_div(area.x - x_pos, 24); x_pos + 24 * t < area.x + area.w; ++t)
		{
			const int x = x_pos + 24 * t, row = mapy + i, col = w - 13 + bp + t + shift;
			const bool classic = i >= -1 && i <= 6 && t >= 0 && t < 12;
			const bool in_crop = x < crop.x + crop.w && x + 24 > crop.x && y < crop.y + crop.h && y + 28 > crop.y;
			bool mirror = false;
			Uint8 *cell;
			const bool walked = classic && (in_crop || (col >= 0 && col < w));
			if (walked)
				cell = walk[(i + 1) * w + t];
			else
				cell = logical_cell(layer, row, col, &mirror);
			if (!cell)
				continue;
			const RenderImage *image = background_image(cell);
			if (!image)
				continue;
			if (mirror)
				image = background_image_mirrored(image);
			display_list_classic_visible(walked);
			render_blit(surface, x, y, image, blend ? RENDER_BLEND : RENDER_COPY, 0, 0, false);
			display_list_classic_visible(true);
		}
	}
}

void IRATTR draw_background_1(SDL_Surface *surface)
{
	RenderTarget target = render_target(surface);
	render_fill(surface, target.origin.x, target.origin.y, target.width, target.height, 0);
	draw_layer(surface, 0, mapXPos, mapYPos, mapXbpPos, backPos, false);
}

void IRATTR draw_background_2(SDL_Surface *surface)
{
	if (map2YDelayMax > 1 && backMove2 < 2)
		backMove2 = (map2YDelay == 1) ? 1 : 0;
	
	if (background2 != 0)
	{
		// water effect combines background 1 and 2 by synchronizing the x coordinate
		draw_layer(surface, 1, smoothies[1] ? mapXPos : mapX2Pos, mapY2Pos, smoothies[1] ? mapXbpPos : mapX2bpPos, backPos2, false);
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
	
	draw_layer(surface, 1, mapX2Pos, mapY2Pos, mapX2bpPos, backPos2, true);
	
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
	
	draw_layer(surface, 2, mapX3Pos, mapY3Pos, mapX3bpPos, backPos3, false);
}

static void filter_screen(RenderTarget target, JE_shortint col, JE_shortint int_, bool filtration, bool transparency)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	for (int y = 0; y < 184 * target.scale; ++y)
	{
		Uint8 *pixel = target.pixels + y * target.physical_pitch + 24 * target.scale;
		raster_filter_row(pixel, 264 * target.scale, col, int_, filtration, transparency);
	}
}

// Camera targets filter the whole world surface; the filter is pointwise, so the classic crop is unchanged.
static void filter_world(RenderTarget target, JE_shortint col, JE_shortint int_, bool filtration, bool transparency)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	for (int y = 0; y < target.height * target.scale; ++y)
	{
		Uint8 *pixel = target.pixels + y * target.physical_pitch;
		raster_filter_row(pixel, target.width * target.scale, col, int_, filtration, transparency);
	}
}

static void replay_filter(const RenderCommand *command, RenderTarget *target, RenderTarget *source)
{
	(target->camera ? filter_world : filter_screen)(*target, command->args[0], command->args[1], command->args[2], command->args[3]);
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
	{
		RenderTarget target = render_target(VGAScreen);
		(target.camera ? filter_world : filter_screen)(target, col, int_, filtrationAvail, explosionTransparent);
	}
}

void JE_checkSmoothies(void)
{
	anySmoothies = (processorType > 2 && (smoothies[1-1] || smoothies[2-1])) || (processorType > 1 && (smoothies[3-1] || smoothies[4-1] || smoothies[5-1]));
}

static inline Uint8 wave_value(bool lava, Uint8 water_hue, Uint8 original, Uint8 shifted_source, Uint8 below, Uint8 above, bool has_source, bool has_above)
{
	if (lava)
	{
		Uint8 value = 0;
		if (has_source)
			value += (shifted_source & 15) * 2;
		value += below & 15;
		if (has_above)
			value += above & 15;
		return value / 4 | 112;
	}
	if ((original & 48) == 0)
		return original;
	return (((original & 15) + (below & 15)) / 2) | (water_hue << 4);
}

/* On a camera, the classic frame (320x185) runs the classic traversal and row carry first, then the rest of the world
 * surface continues outward with the same phase w = 320 y + x (per 8-unit group) and direct neighbours. */
// Base of world row y for one subpixel plane: the pixel at x is base + x * scale.
static inline Uint8 *world_row(RenderTarget target, int y, int plane)
{
	return render_row(target, y - target.origin.y, target.scale == 2 ? plane >> 1 : 0) - target.origin.x * target.scale + (plane & 1);
}

// Classic row carry within the 320-unit frame: rows[0..2] are the bases of the rows above, at and below the pixel's row.
static inline Uint8 *carry_pixel(Uint8 *const *rows, int x, int scale)
{
	if (x < 0) return rows[0] + (x + CLASSIC_UI_WIDTH) * scale;
	if (x >= CLASSIC_UI_WIDTH) return rows[2] + (x - CLASSIC_UI_WIDTH) * scale;
	return rows[1] + x * scale;
}

/* On a camera, the classic frame (320x185) runs the classic traversal and row carry first, then the rest of the world
 * surface continues outward with the same phase w = 320 y + x (per 8-unit group) and direct neighbours. */
static void wave_camera(RenderTarget dst, RenderTarget src, bool lava, Uint8 water_hue, bool accelerated)
{
	assert(dst.scale == src.scale && dst.origin.x == src.origin.x && dst.origin.y == src.origin.y);
	const int scale = dst.scale;
	const bool paired = accelerated && scale == 2;
	for (int plane = 0; plane < scale * scale; ++plane)
	{
		if (paired && (plane & 1)) continue;
		int w = 320 * 185 - 1;
		for (int y = 184; y >= 0; --y)
		{
			// Destination rows y-2..y+2 serve the carried neighbours of rows y-1 and y+1; source rows y-1..y+1.
			Uint8 *d[5], *s[3];
			for (int k = 0; k < 5; ++k)
				d[k] = world_row(dst, y + k - 2, plane);
			for (int k = 0; k < 3; ++k)
				s[k] = world_row(src, y + k - 1, plane);
			for (int x = 319; x >= 0; x -= 8)
			{
				int waver = lava ? abs(((w >> 9) & 15) - 8) - 1 : abs(((w >> 10) & 7) - 4) - 1;
				w -= 8;
				// Carried edges retain the scalar traversal; interior groups preserve the same recurrence.
				if (accelerated && y > 0 && x > 7 && x < 319)
				{
					const int left = x - 7, shifted = left + waver;
					if (paired)
					{
						if (lava && dst.surface == src.surface && waver > 0)
							raster_lava_inplace_pairs8(d[2] + left * scale, d[3] + shifted * scale, d[1] + shifted * scale, waver);
						else
							raster_wave_pairs8(d[2] + left * scale, s[1] + left * scale, s[1] + shifted * scale,
							                   d[3] + shifted * scale, d[1] + shifted * scale, lava, water_hue);
					}
					else if (lava && dst.surface == src.surface && waver > 0)
						raster_lava_inplace8(d[2] + left * scale, d[3] + shifted * scale, d[1] + shifted * scale, scale, waver);
					else
						raster_wave8(d[2] + left * scale, s[1] + left * scale, s[1] + shifted * scale,
						             d[3] + shifted * scale, d[1] + shifted * scale, scale, lava, water_hue);
					continue;
				}
				for (int i = 0; i < 8; ++i)
				{
					const int offset = y * CLASSIC_UI_WIDTH + x - i, shifted_x = x - i + waver;
					for (int horizontal = 0; horizontal < (paired ? 2 : 1); ++horizontal)
					{
						Uint8 *pixel = d[2] + (x - i) * scale + horizontal;
						*pixel = wave_value(lava, water_hue, s[1][(x - i) * scale + horizontal], carry_pixel(s, shifted_x, scale)[horizontal],
							carry_pixel(d + 2, shifted_x, scale)[horizontal], carry_pixel(d, shifted_x, scale)[horizontal],
							offset + waver >= 0, offset + waver - CLASSIC_UI_WIDTH >= 0);
					}
				}
			}
		}
		const int x0 = dst.origin.x + 8, x1 = dst.origin.x + dst.width - 8, y0 = dst.origin.y + 1, y1 = dst.origin.y + dst.height - 1;
		for (int y = y1 - 1; y >= y0; --y)
		{
			Uint8 *above = world_row(dst, y - 1, plane), *row = world_row(dst, y, plane), *below = world_row(dst, y + 1, plane);
			const Uint8 *source = world_row(src, y, plane);
			// Inside the classic rows, only the margins left and right of the classic frame remain.
			const bool classic_row = y >= 0 && y <= 184;
			for (int x = x1 - 1; x >= x0; --x)
			{
				if (classic_row && x >= 0 && x < CLASSIC_UI_WIDTH)
				{
					x = 0;
					continue;
				}
				const int phase = CLASSIC_UI_WIDTH * y + (x | 7);
				const int waver = lava ? abs(((phase >> 9) & 15) - 8) - 1 : abs(((phase >> 10) & 7) - 4) - 1;
				if (accelerated && (x & 7) == 7 && x - 7 >= x0 && (!classic_row || x < 0 || x - 7 >= CLASSIC_UI_WIDTH))
				{
					const int left = x - 7, shifted = left + waver;
					if (paired)
					{
						if (lava && dst.surface == src.surface && waver > 0)
							raster_lava_inplace_pairs8(row + left * scale, below + shifted * scale, above + shifted * scale, waver);
						else
							raster_wave_pairs8(row + left * scale, source + left * scale, source + shifted * scale,
							                   below + shifted * scale, above + shifted * scale, lava, water_hue);
					}
					else if (lava && dst.surface == src.surface && waver > 0)
						raster_lava_inplace8(row + left * scale, below + shifted * scale, above + shifted * scale, scale, waver);
					else
						raster_wave8(row + left * scale, source + left * scale, source + shifted * scale,
						             below + shifted * scale, above + shifted * scale, scale, lava, water_hue);
					x -= 7;
					continue;
				}
				for (int horizontal = 0; horizontal < (paired ? 2 : 1); ++horizontal)
					row[x * scale + horizontal] = wave_value(lava, water_hue, source[x * scale + horizontal], source[(x + waver) * scale + horizontal],
						below[(x + waver) * scale + horizontal], above[(x + waver) * scale + horizontal], true, true);
			}
		}
	}
}

static void wave_filter_impl(RenderTarget dst, RenderTarget src, bool lava, Uint8 water_hue, bool accelerated)
{
	if (dst.camera)
	{
		wave_camera(dst, src, lava, water_hue, accelerated);
		return;
	}
	assert(dst.scale == src.scale && dst.pitch == src.pitch && dst.pitch == CLASSIC_UI_WIDTH);
	assert(!dst.origin.x && !dst.origin.y && !src.origin.x && !src.origin.y);
	// Each subpixel plane retains the logical phase and reverse traversal; row bases make every read base + x * scale.
	const int scale = dst.scale;
	const bool paired = accelerated && scale == 2;
	for (int plane = 0; plane < scale * scale; ++plane)
	{
		if (paired && (plane & 1)) continue;
		int w = 320 * 185 - 1;
		for (int y = 184; y >= 0; --y)
		{
			Uint8 *d[5], *s[3];
			for (int k = 0; k < 5; ++k)
				d[k] = world_row(dst, y + k - 2, plane);
			for (int k = 0; k < 3; ++k)
				s[k] = world_row(src, y + k - 1, plane);
			for (int x = 319; x >= 0; x -= 8)
			{
				int waver = lava ? abs(((w >> 9) & 15) - 8) - 1 : abs(((w >> 10) & 7) - 4) - 1;
				w -= 8;
				// Carried edges retain the scalar traversal; interior groups preserve the same recurrence.
				if (accelerated && y > 0 && x > 7 && x < 319)
				{
					const int left = x - 7, shifted = left + waver;
					if (paired)
					{
						if (lava && dst.surface == src.surface && waver > 0)
							raster_lava_inplace_pairs8(d[2] + left * scale, d[3] + shifted * scale, d[1] + shifted * scale, waver);
						else
							raster_wave_pairs8(d[2] + left * scale, s[1] + left * scale, s[1] + shifted * scale,
							                   d[3] + shifted * scale, d[1] + shifted * scale, lava, water_hue);
					}
					else if (lava && dst.surface == src.surface && waver > 0)
						raster_lava_inplace8(d[2] + left * scale, d[3] + shifted * scale, d[1] + shifted * scale, scale, waver);
					else
						raster_wave8(d[2] + left * scale, s[1] + left * scale, s[1] + shifted * scale,
						             d[3] + shifted * scale, d[1] + shifted * scale, scale, lava, water_hue);
					continue;
				}
				for (int i = 0; i < 8; ++i)
				{
					int offset = y * dst.pitch + x - i;
					int source_offset = y * src.pitch + x - i;
					for (int horizontal = 0; horizontal < (paired ? 2 : 1); ++horizontal)
					{
						Uint8 *pixel = d[2] + (x - i) * scale + horizontal;
						Uint8 original = s[1][(x - i) * scale + horizontal];
						int shifted_x = x - i + waver;
						Uint8 *below = carry_pixel(d + 2, shifted_x, scale) + horizontal;
						if (lava)
						{
							Uint8 value = 0;
							if (source_offset + waver >= 0)
								value += (carry_pixel(s, shifted_x, scale)[horizontal] & 15) * 2;
							value += *below & 15;
							if (offset + waver - dst.pitch >= 0)
								value += carry_pixel(d, shifted_x, scale)[horizontal] & 15;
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
}

static void wave_filter(RenderTarget dst, RenderTarget src, bool lava, Uint8 water_hue)
{
	wave_filter_impl(dst, src, lava, water_hue, true);
}

#ifdef OPENTYRIAN_DEV_HARNESS
void backgrnd_test_wave(SDL_Surface *dst, SDL_Surface *src, bool lava, Uint8 water_hue, bool accelerated)
{
	wave_filter_impl(render_target(dst), render_target(src), lava, water_hue, accelerated);
}
#endif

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

// Blends the frame in src into the previous frame in dst; a fresh history is the frame itself.
static void temporal_blur(RenderTarget dst, RenderTarget src, bool ice, bool fresh)
{
	assert(dst.scale == src.scale && dst.camera == src.camera);
	// Pointwise: camera targets blend their whole world surface.
	const int rows = dst.camera ? dst.height : 184, columns = dst.camera ? dst.width : 320;
	for (int y = 0; y < rows * dst.scale; ++y)
	{
		Uint8 *pixel = dst.pixels + y * dst.physical_pitch;
		const Uint8 *original = src.pixels + y * src.physical_pitch;
		for (int x = 0; x < columns * dst.scale; ++x, ++pixel, ++original)
			{
				*pixel = (((*original & 15) + ((fresh ? *original : *pixel) & 15)) / 2) | (ice ? 128 : *original & 240);
			}
	}
}

static void replay_blur(const RenderCommand *command, RenderTarget *target, RenderTarget *source)
{
	temporal_blur(*target, *source, command->args[0], command->args[1]);
}

void iced_blur_filter(SDL_Surface *dst, SDL_Surface *src)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	const int args[] = { true, view_history_fresh() };
	if (!display_list_record(RENDER_OP_BLUR, replay_blur, dst, src, args, COUNTOF(args), true, RENDER_BOX_ALL))
		temporal_blur(render_target(dst), render_target(src), true, args[1]);
}

void blur_filter(SDL_Surface *dst, SDL_Surface *src)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	const int args[] = { false, view_history_fresh() };
	if (!display_list_record(RENDER_OP_BLUR, replay_blur, dst, src, args, COUNTOF(args), true, RENDER_BOX_ALL))
		temporal_blur(render_target(dst), render_target(src), false, args[1]);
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

static void star_pixel(SDL_Surface *surface, RenderTarget target, int x, int y, int color, bool visible)
{
	const int args[] = { x, y, color };
	display_list_classic_visible(visible);
	if (!display_list_record(RENDER_OP_STAR, replay_star_pixel, surface, NULL, args, COUNTOF(args), false, (RenderBox){ x, y, x + 1, y + 1 }) && (visible || target.camera))
		draw_star_pixel(target, x, y, color);
	display_list_classic_visible(true);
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
				const int x = offset % CLASSIC_UI_WIDTH, y = offset / CLASSIC_UI_WIDTH, color = star->color - (n ? 4 : 0);
				star_pixel(surface, target, x, y, color, visible);
				if (!target.camera)
					continue;
				// The field wraps every 65536 offsets; a camera also shows each star where it re-enters above row 0, and beside the left edge.
				if (offset >= 65536 - 28 * CLASSIC_UI_WIDTH)
				{
					const int above = offset - 65536, row = floor_div(above, CLASSIC_UI_WIDTH);
					star_pixel(surface, target, above - CLASSIC_UI_WIDTH * row, row, color, false);
				}
				if (x >= CLASSIC_UI_WIDTH - 4)
					star_pixel(surface, target, x - CLASSIC_UI_WIDTH, y, color, false);
			}
		}
	}
}
