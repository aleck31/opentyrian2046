/*
 * OpenTyrian: A modern cross-platform port of Tyrian
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the
 * GNU General Public License as published by the Free Software Foundation; either version 2 of the
 * License, or (at your option) any later version.
 */
#include "dev_harness.h"

#ifdef OPENTYRIAN_DEV_HARNESS

#include "font.h"
#include "fonthand.h"
#include "sprite.h"
#include "vga256d.h"
#include "mtrand.h"
#include "palette.h"
#include "player.h"
#include "shots.h"
#include "varz.h"
#include "video.h"

#include <stdio.h>
#include <stdlib.h>

#ifdef WITH_SDL3
#define DUMP_LE32 SDL_Swap32LE
#define DUMP_LE64 SDL_Swap64LE
#else
#define DUMP_LE32 SDL_SwapLE32
#define DUMP_LE64 SDL_SwapLE64
#endif

static bool fast = false;
static int demo = 0;
static FILE *dump = NULL;
static long frames_left = -1;
static Uint32 virtual_ticks = 0;
static Uint64 frame_number = 0;

static Uint64 state_value(Uint64 hash, Uint64 value)
{
	for (unsigned int byte = 0; byte < 8; ++byte)
	{
		hash = (hash ^ (value & 0xff)) * 1099511628211ULL;
		value >>= 8;
	}
	return hash;
}

static Uint64 frame_state(void)
{
	Uint64 hash = mt_state_hash();
#define HASH_VALUE(value) hash = state_value(hash, (Uint64)(value))
	HASH_VALUE(curLoc);
	HASH_VALUE(eventLoc);
	HASH_VALUE(levelTimerCountdown);
	HASH_VALUE(power);
	HASH_VALUE(demo_keys);
	HASH_VALUE(demo_keys_wait);
	for (unsigned int i = 0; i < COUNTOF(player); ++i)
	{
		HASH_VALUE(player[i].x);
		HASH_VALUE(player[i].y);
		HASH_VALUE(player[i].x_velocity);
		HASH_VALUE(player[i].y_velocity);
		HASH_VALUE(player[i].armor);
		HASH_VALUE(player[i].shield);
		HASH_VALUE(player[i].cash);
		HASH_VALUE(player[i].is_alive);
		HASH_VALUE(player[i].invulnerable_ticks);
		HASH_VALUE(player[i].exploding_ticks);
		for (unsigned int j = 0; j < 2; ++j)
		{
			HASH_VALUE(player[i].items.weapon[j].id);
			HASH_VALUE(player[i].items.weapon[j].power);
			HASH_VALUE(player[i].sidekick[j].x);
			HASH_VALUE(player[i].sidekick[j].y);
			HASH_VALUE(player[i].sidekick[j].ammo);
			HASH_VALUE(player[i].sidekick[j].charge);
		}
	}
	for (unsigned int i = 0; i < COUNTOF(enemy); ++i)
	{
		HASH_VALUE(enemyAvail[i]);
		HASH_VALUE(enemy[i].ex);
		HASH_VALUE(enemy[i].ey);
		HASH_VALUE(enemy[i].exc);
		HASH_VALUE(enemy[i].eyc);
		HASH_VALUE(enemy[i].armorleft);
		HASH_VALUE(enemy[i].enemycycle);
	}
	for (unsigned int i = 0; i < COUNTOF(shotAvail); ++i)
	{
		HASH_VALUE(shotAvail[i]);
		HASH_VALUE(playerShotData[i].shotX);
		HASH_VALUE(playerShotData[i].shotY);
		HASH_VALUE(playerShotData[i].shotAni);
	}
	for (unsigned int i = 0; i < COUNTOF(enemyShot); ++i)
	{
		HASH_VALUE(enemyShotAvail[i]);
		HASH_VALUE(enemyShot[i].sx);
		HASH_VALUE(enemyShot[i].sy);
		HASH_VALUE(enemyShot[i].duration);
	}
#undef HASH_VALUE
	return hash;
}

void dev_harness_init(void)
{
	const char *v;

	if ((v = getenv("OPENTYRIAN_SEED")) != NULL)
		mt_srand(strtoul(v, NULL, 10));
	if ((v = getenv("OPENTYRIAN_DEMO")) != NULL)
		demo = atoi(v);
	if ((v = getenv("OPENTYRIAN_FAST")) != NULL)
		fast = atoi(v) != 0;
	if ((v = getenv("OPENTYRIAN_FRAMES")) != NULL)
		frames_left = atol(v);
	if ((v = getenv("OPENTYRIAN_DUMP")) != NULL)
	{
		dump = fopen(v, "wb");
		if (dump == NULL)
		{
			fprintf(stderr, "dev harness: cannot write %s\n", v);
			exit(EXIT_FAILURE);
		}
	}
	virtual_ticks = SDL_GetTicks();
}

bool dev_harness_start_demo(void)
{
	if (demo < 1 || demo > 5)
		return false;

	demo_num = demo - 1;  // load_next_demo() increments before loading
	demo = 0;
	return true;
}

bool dev_harness_fast(void)
{
	return fast;
}

Uint32 dev_harness_ticks(void)
{
	return fast ? virtual_ticks : (Uint32)SDL_GetTicks();
}

void dev_harness_advance_to(Uint32 ticks)
{
	if ((Sint32)(ticks - virtual_ticks) > 0)
		virtual_ticks = ticks;
}

void dev_harness_frame(const SDL_Surface *surface)
{
	if (dump != NULL)
	{
		if (frame_number == 0)
		{
			const Uint32 header[] = {
				DUMP_LE32(surface->w), DUMP_LE32(surface->h),
				DUMP_LE32(main_window_tex_format->format), 0
			};
			fwrite("OTYRFRM1", 1, 8, dump);
			fwrite(header, sizeof(header), 1, dump);
		}
		const Uint64 metadata[] = { DUMP_LE64(frame_number), DUMP_LE64(frame_state()) };
		fwrite(metadata, sizeof(metadata), 1, dump);
		for (int y = 0; y < surface->h; ++y)
			fwrite((const Uint8 *)surface->pixels + y * surface->pitch, 1, surface->w, dump);
		fwrite(rgb_palette, sizeof(rgb_palette[0]), 256, dump);
	}
	frame_number++;

	if (frames_left > 0 && --frames_left == 0)
	{
		if (dump != NULL)
			fclose(dump);
		exit(EXIT_SUCCESS);
	}
}

static void fixture_background(SDL_Surface *surface, int scale)
{
	for (int y = 0; y < surface->h; ++y)
		for (int x = 0; x < surface->w; ++x)
			((Uint8 *)surface->pixels)[y * surface->pitch + x] = (x / scale + 3 * (y / scale)) & 255;
}

void dev_harness_raster(void)
{
	const char *density = getenv("OPENTYRIAN_RASTER_SCALE");
	const int scale = density ? atoi(density) : 1;
	if (scale != 1 && scale != 2)
		abort();
	SDL_Surface *surface = render_create_surface(320 * scale, 200 * scale);
	SDL_SetNumberProperty(SDL_GetSurfaceProperties(surface), "tyrian.render_scale", scale);
	static const int values[] = { -31, -16, -1, 0, 14, 31 };
	for (unsigned int table = 0; table < 7; ++table)
		for (unsigned int mode = 0; mode < 7; ++mode)
			for (unsigned int v = 0; v < COUNTOF(values); ++v)
			{
				fixture_background(surface, scale);
				for (unsigned int i = 0; i < sprite_table[table].count; ++i)
				{
					if (!sprite_exists(table, i))
						continue;
					int x = (i * 47) % 340 - 10, y = (i * 29) % 220 - 10;
					switch (mode)
					{
					case 0: blit_sprite(surface, x, y, table, i); break;
					case 1: blit_sprite_blend(surface, x, y, table, i); break;
					case 2: blit_sprite_hv_unsafe(surface, x, y, table, i, i % 16, values[v]); break;
					case 3: blit_sprite_hv(surface, x, y, table, i, i % 16, values[v]); break;
					case 4: blit_sprite_hv_blend(surface, x, y, table, i, i % 16, values[v]); break;
					case 5: blit_sprite_dark(surface, x, y, table, i, false); break;
					case 6: blit_sprite_dark(surface, x, y, table, i, true); break;
					}
				}
				dev_harness_frame(surface);
			}
	const char *banks = "#$%'(0123456789@^abcdefghijklmnoprstuv~";
	for (const char *bank = banks; *bank; ++bank)
	{
		Sprite2_array sheet = { 0 };
		JE_loadCompShapes(&sheet, *bank);
		const int count = SDL_Swap16LE(*(Uint16 *)sheet.data) / 2;
		for (unsigned int mode = 0; mode < 6; ++mode)
		{
			fixture_background(surface, scale);
			for (int i = 1; i <= count; ++i)
			{
				int x = (i * 23) % 340 - 10, y = (i * 31) % 220 - 10;
				switch (mode)
				{
				case 0: blit_sprite2(surface, x, y, sheet, i); break;
				case 1: blit_sprite2_clip(surface, x, y, sheet, i); break;
				case 2: blit_sprite2_blend(surface, x, y, sheet, i); break;
				case 3: blit_sprite2_darken(surface, x, y, sheet, i); break;
				case 4: blit_sprite2_filter(surface, x, y, sheet, i, (i % 16) << 4); break;
				case 5: blit_sprite2_filter_clip(surface, x, y, sheet, i, (i % 16) << 4); break;
				}
			}
			dev_harness_frame(surface);
		}
		free_sprite2s(&sheet);
	}
	fixture_background(surface, scale);
	JE_pix3(surface, 1, 1, 42);
	JE_pix3(surface, 318, 198, 80);
	JE_rectangle(surface, 2, 4, 317, 197, 88);
	fill_rectangle_xy(surface, -3, -2, 40, 30, 0);
	fill_rectangle_wh(surface, 230, 170, 120, 60, 62);
	JE_barShade(surface, 8, 8, 150, 60);
	JE_barBright(surface, 16, 16, 310, 100);
	draw_segmented_gauge(surface, 20, 120, 32, 8, 5, 10, 123);
	dev_harness_frame(surface);
	for (int font = 0; font < 3; ++font)
	{
		fixture_background(surface, scale);
		draw_font_hv_shadow(surface, 160, 15, "Tyrian ~2046~ Aa09!?", font, centered, 4, -1, false, 1);
		draw_font_hv_full_shadow(surface, 319, 50, "edge clipping", font, right_aligned, 14, 12, true, 2);
		draw_font_hv_blend(surface, 4, 90, "palette ramps", font, left_aligned, 7, 14);
		JE_outTextAdjust(surface, 15, 130, "Original metrics", 12, -3, font, true);
		dev_harness_frame(surface);
	}
	printf("raster fixtures: %llu frames at %dx%d\n", (unsigned long long)frame_number, surface->w, surface->h);
	if (dump)
		fclose(dump);
	exit(EXIT_SUCCESS);
}

#endif
