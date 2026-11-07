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
#include "varz.h"

#include <stdio.h>
#include <stdlib.h>

static bool fast = false;
static int demo = 0;
static FILE *dump = NULL;
static long frames_left = -1;
static Uint32 virtual_ticks = 0;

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
		for (int y = 0; y < surface->h; ++y)
			fwrite((const Uint8 *)surface->pixels + y * surface->pitch, 1, surface->w, dump);
		fwrite(rgb_palette, sizeof(rgb_palette[0]), 256, dump);
	}

	if (frames_left > 0 && --frames_left == 0)
	{
		if (dump != NULL)
			fclose(dump);
		exit(EXIT_SUCCESS);
	}
}

#endif
