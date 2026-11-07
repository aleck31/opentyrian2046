/*
 * OpenTyrian: A modern cross-platform port of Tyrian
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the
 * GNU General Public License as published by the Free Software Foundation; either version 2 of the
 * License, or (at your option) any later version.
 */
#include "dev_harness.h"

#ifdef OPENTYRIAN_DEV_HARNESS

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

#endif
