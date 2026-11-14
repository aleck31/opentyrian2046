/*
 * OpenTyrian: A modern cross-platform port of Tyrian
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the
 * GNU General Public License as published by the Free Software Foundation; either version 2 of the
 * License, or (at your option) any later version.
 */
#include "dev_harness.h"
#include "view.h"
#include "wide_polish.h"
#include "network.h"
#include "menu_frames.h"

#ifdef OPENTYRIAN_DEV_HARNESS

#include "backgrnd.h"
#include "digest.h"
#include "diagnostics.h"
#include "display_list.h"
#include "gameplay_clock.h"
#include "destruct.h"
#include "editship.h"
#include "episodes.h"
#include "game_menu.h"
#include "hd_assets.h"
#include "hd_integrity.h"
#include "file.h"
#include "pack.h"
#include "mainint.h"
#include "joystick.h"
#include "keyboard.h"
#include "config.h"
#include "mouse.h"
#include "nortsong.h"
#include "xmas.h"
#include "picload.h"
#include "starlib.h"
#include "tyrian2.h"
#include "font.h"
#include "fonthand.h"
#include "cjk_font.h"
#include "cjk_layout.h"
#include "i18n.h"
#include "sprite.h"
#include "vga256d.h"
#include "mtrand.h"
#include "palette.h"
#include "pcxmast.h"
#include "hud.h"
#include "pickup_art.h"
#include "player.h"
#include "shots.h"
#include "varz.h"
#include "video.h"

#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <errno.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#ifdef WITH_SDL3
#define DUMP_LE32 SDL_Swap32LE
#define DUMP_LE64 SDL_Swap64LE
#else
#define DUMP_LE32 SDL_SwapLE32
#define DUMP_LE64 SDL_SwapLE64
#endif

static bool cube_fixture, cube_poll_ready;
static int cube_fixture_menu, cube_fixture_selection, cube_fixture_scroll, cube_fixture_rows;
static bool cube_fixture_translated;
static bool fixture_cube_events(bool clear_new);
static bool i18n_fixture_input, i18n_setup_fixture, i18n_setup_ready;
static int i18n_setup_menu, i18n_setup_selection, i18n_setup_picker, i18n_setup_value, i18n_setup_count;
static bool fixture_i18n_setup_events(bool clear_new);
static bool fast = false;
static int demo = 0;
static bool selected_demo;
static FILE *dump = NULL, *golden = NULL;
static Uint64 tick_number;
static bool in_tick, exit_pending, golden_classic = true;
static long frames_left = -1;
static Uint32 virtual_ticks = 0;
static Uint64 frame_number = 0;
static const SDL_Surface *fixture_surface;
static FILE *pacing_trace;
static Uint64 virtual_remainder_ns;
static unsigned int render_stall_ms, replay_stall_ms;
static bool force_history, hide_hud, view_trace;
// 1: the classic playfield of every frame; 2: whole classic screens outside gameplay, the playfield in it.
static int golden_crop;
static int dump_width, dump_height;
static Uint64 *dump_frames, *screenshot_frames;
static size_t dump_frame_count, screenshot_frame_count;
static const char *screenshot_dir;
static bool screenshot_due;

// Parses "a,b,c-d" into a sorted list of ordinals.
static Uint64 *parse_ordinals(const char *text, size_t *count)
{
	Uint64 *list = NULL;
	size_t used = 0, capacity = 0;
	while (*text)
	{
		char *end;
		unsigned long long first = strtoull(text, &end, 10), last = first;
		if (end == text) exit(EXIT_FAILURE);
		if (*end == '-')
		{
			text = end + 1;
			last = strtoull(text, &end, 10);
			if (end == text || last < first) exit(EXIT_FAILURE);
		}
		for (unsigned long long value = first; value <= last; ++value)
		{
			if (used == capacity)
			{
				capacity = capacity ? capacity * 2 : 64;
				list = realloc(list, capacity * sizeof(*list));
				if (!list) abort();
			}
			list[used++] = value;
		}
		text = *end == ',' ? end + 1 : end;
		if (*end && *end != ',') exit(EXIT_FAILURE);
	}
	*count = used;
	return list;
}

static bool listed(const Uint64 *list, size_t count, Uint64 value)
{
	for (size_t i = 0; i < count; ++i)
		if (list[i] == value)
			return true;
	return false;
}
static bool skip_enabled;
static Uint32 skip_state;
static unsigned int skip_remaining;

static void extra_session_start(void);
static void extra_tick_begin(void);
static void extra_tick_end(void);
static void extra_modal_begin(const char *name);
static void extra_modal_end(void);
static SDL_Scancode extra_map_key(void);
static int extra_service_events(bool clear_new);
static void extra_saves_walk(void);
static bool save_retry_start(void);
static void save_load_report(void);
static void save_test_init(void);
static void save_retry_tick(void);
static void menu_test_trace(const char *screen, int page, int selection);
static void menu_test_init(void);

#include "dev_input.inc"
#include "dev_network.inc"
#include "dev_ui.inc"
#include "dev_menu_test.inc"
#include "dev_extra.inc"
#include "dev_saves.inc"
#include "dev_perf.inc"
#include "dev_frames.inc"
#include "dev_kernels.inc"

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
	if ((v = getenv("OPENTYRIAN_GOLDEN")) != NULL)
	{
		golden = fopen(v, "wb");
		if (!golden)
			exit(EXIT_FAILURE);
	}
	if ((v = getenv("OPENTYRIAN_GOLDEN_CLASSIC")) != NULL)
		golden_classic = atoi(v) != 0;
	if ((v = getenv("OPENTYRIAN_PACING_TRACE")) != NULL)
	{
		pacing_trace = fopen(v, "wb");
		if (!pacing_trace) exit(EXIT_FAILURE);
		fprintf(pacing_trace, "OTYRPACE1\n");
	}
	if ((v = getenv("OPENTYRIAN_RENDER_STALL_MS")) != NULL)
	{
		char *end;
		unsigned long value = strtoul(v, &end, 10);
		if (*end || value > 60000) exit(EXIT_FAILURE);
		render_stall_ms = value;
	}
	if ((v = getenv("OPENTYRIAN_REPLAY_STALL_MS")) != NULL)
	{
		char *end;
		unsigned long value = strtoul(v, &end, 10);
		if (*end || value > 60000) exit(EXIT_FAILURE);
		replay_stall_ms = value;
	}
	if ((v = getenv("OPENTYRIAN_FORCE_HISTORY")) != NULL)
		force_history = atoi(v) != 0;
	if ((v = getenv("OPENTYRIAN_DUMP_FRAMES")) != NULL)
		dump_frames = parse_ordinals(v, &dump_frame_count);
	screenshot_dir = getenv("OPENTYRIAN_SCREENSHOT");
	if (screenshot_dir && (v = getenv("OPENTYRIAN_SCREENSHOT_FRAMES")) != NULL)
		screenshot_frames = parse_ordinals(v, &screenshot_frame_count);
	if ((v = getenv("OPENTYRIAN_GOLDEN_CROP")) != NULL)
		golden_crop = atoi(v);
	if ((v = getenv("OPENTYRIAN_NO_OVERLAYS")) != NULL)
		hide_hud = atoi(v) != 0;
	if ((v = getenv("OPENTYRIAN_SKIP_SEED")) != NULL)
	{
		char *end;
		errno = 0;
		unsigned long long seed = strtoull(v, &end, 10);
		if (!isdigit((unsigned char)*v) || errno || *end || seed > UINT32_MAX || !fast) input_fail("skip seed requires FAST and a 32-bit seed");
		skip_enabled = true;
		skip_state = seed;
	}
	input_session_init();
	save_test_init();
	menu_test_init();
	perf_init();
	view_trace = getenv("OPENTYRIAN_VIEW_TRACE") && atoi(getenv("OPENTYRIAN_VIEW_TRACE"));
	virtual_ticks = SDL_GetTicks();
}

bool dev_harness_start_demo(void)
{
	if (demo < 1 || demo > 5)
		return false;

	demo_num = demo - 1;  // load_next_demo() increments before loading
	selected_demo = true;
	demo = 0;
	return true;
}

void dev_harness_demo_end(void)
{
	if (!selected_demo || frames_left != 0)
		return;
	if (golden)
		fprintf(golden, "E %llu %llu demo-end\n", (unsigned long long)frame_number, (unsigned long long)tick_number);
	diagnostics_report();
	printf("dev harness: demo-end frames=%llu ticks=%llu\n", (unsigned long long)frame_number, (unsigned long long)tick_number);
	exit(EXIT_SUCCESS);
}

bool dev_harness_fast(void)
{
	return fast;
}

bool dev_harness_present(bool normal, bool capped)
{
	if (!skip_enabled || !in_tick) return normal;
	if (capped)
	{
		skip_remaining = 0;
		return true;
	}
	if (session.active && (tick_number + 1 == session.count ||
	    (tick_number + 1 < session.count && session.ticks[tick_number + 1].action)))
	{
		skip_remaining = 0;
		return true;
	}
	if (!skip_remaining)
	{
		skip_state = skip_state * 1664525u + 1013904223u;
		skip_remaining = 1 + (skip_state >> 30);
	}
	return --skip_remaining == 0;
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

void dev_harness_advance_step(Uint64 period_ns)
{
	if (session.active) session.elapsed_ns += period_ns;
	virtual_remainder_ns += period_ns;
	virtual_ticks += virtual_remainder_ns / 1000000;
	virtual_remainder_ns %= 1000000;
}

void dev_harness_render_stall(void)
{
	if (render_stall_ms)
	{
		DIAGNOSTIC_SCOPE(DIAG_WAIT);
		SDL_Delay(render_stall_ms);
	}
}

bool dev_harness_hide_hud(void)
{
	return hide_hud;
}

bool dev_harness_screenshot(char *path, size_t size)
{
	if (!screenshot_due)
		return false;
	screenshot_due = false;
	snprintf(path, size, "%s/%06llu.bmp", screenshot_dir, (unsigned long long)(frame_number - 1));
	return true;
}

void dev_harness_replay_stall(void)
{
	if (replay_stall_ms)
		SDL_Delay(replay_stall_ms);
}

bool dev_harness_force_history(void)
{
	return force_history;
}

static void digest_value(Digest *digest, Uint64 value)
{
	unsigned char bytes[8];
	for (unsigned int i = 0; i < 8; ++i)
		bytes[i] = value >> (8 * i);
	digest_update(digest, bytes, sizeof(bytes));
}

static void tick_state(unsigned char *state, unsigned char *rng)
{
	Digest digest;
	digest_init(&digest, 160);
#define VALUE(v) digest_value(&digest, (Uint64)(v))
	VALUE(frame_state());
	VALUE(backPos); VALUE(backPos2); VALUE(backPos3);
	VALUE(backMove); VALUE(backMove2); VALUE(backMove3);
	VALUE(mapY); VALUE(mapY2); VALUE(mapY3);
	VALUE(mapXPos); VALUE(mapX2Pos); VALUE(mapX3Pos);
	VALUE(mapYPos - &megaData1.mainmap[0][0]);
	VALUE(mapY2Pos - &megaData2.mainmap[0][0]);
	VALUE(mapY3Pos - &megaData3.mainmap[0][0]);
	VALUE(endLevel); VALUE(reallyEndLevel); VALUE(levelEnd); VALUE(stopBackgrounds);
	VALUE(stopBackgroundNum); VALUE(enemyOnScreen); VALUE(enemyKilled); VALUE(totalEnemy);
	VALUE(chargeWait); VALUE(chargeLevel); VALUE(flareDuration); VALUE(astralDuration);
	VALUE(zinglonDuration); VALUE(specialWait); VALUE(nextSpecialWait); VALUE(last_superpixel);
	Uint32 angle;
	memcpy(&angle, &optionSatelliteRotate, sizeof(angle));
	VALUE(angle);
	for (unsigned int i = 0; i < COUNTOF(player); ++i)
	{
		Player *p = &player[i];
		VALUE(p->shield_max); VALUE(p->initial_armor); VALUE(p->weapon_mode); VALUE(p->superbombs);
		VALUE(p->purple_balls_needed); VALUE(p->x_friction_ticks); VALUE(p->y_friction_ticks);
		VALUE(p->delta_x_shot_move); VALUE(p->delta_y_shot_move);
		VALUE(p->last_x_shot_move); VALUE(p->last_y_shot_move);
		VALUE(*p->lives);
		for (unsigned int j = 0; j < 20; ++j) { VALUE(p->old_x[j]); VALUE(p->old_y[j]); }
		for (unsigned int j = 0; j < 2; ++j)
		{
			VALUE(p->sidekick[j].ammo_refill_ticks); VALUE(p->sidekick[j].animation_frame);
			VALUE(p->sidekick[j].charge_ticks); VALUE(p->sidekick[j].animation_enabled);
		}
	}
#include "dev_state.inc"
#undef VALUE
	digest_final(&digest, state);
	digest_init(&digest, 160);
	mt_state_digest(&digest);
	digest_final(&digest, rng);
}

void dev_harness_tick_begin(void)
{
	in_tick = true;
	save_retry_tick();
	input_tick_begin();
	perf_tick_begin();
}

void dev_harness_tick_end(void)
{
	unsigned char state[20], rng[20];
	if (dump || golden) tick_state(state, rng);
	if (dump)
	{
		Uint64 ordinal = DUMP_LE64(tick_number);
		fputc('T', dump);
		fwrite(&ordinal, sizeof(ordinal), 1, dump);
		fwrite(state, sizeof(state), 1, dump);
		fwrite(rng, sizeof(rng), 1, dump);
	}
	if (golden)
	{
		char a[41], b[41];
		digest_hex(state, 20, a); digest_hex(rng, 20, b);
		fprintf(golden, "T %llu %s %s\n", (unsigned long long)tick_number, a, b);
	}
	if (pacing_trace)
		fprintf(pacing_trace, "T %llu %llu\n", (unsigned long long)tick_number, (unsigned long long)SDL_GetTicksNS());
	++tick_number;
	in_tick = false;
	input_tick_end();
	if (exit_pending)
		exit(EXIT_SUCCESS);
}

void dev_harness_frame(const SDL_Surface *surface)
{
	DIAGNOSTIC_SCOPE(DIAG_WAIT);
	if (fixture_surface)
		surface = fixture_surface;
	perf_frame(surface);
	if (pacing_trace)
	{
		if (view_trace)
			fprintf(pacing_trace, "V %llu %d %d\n", (unsigned long long)frame_number, surface->w, surface->h);
		fprintf(pacing_trace, "F %llu %lld\n", (unsigned long long)frame_number, in_tick ? (long long)tick_number : -1LL);
	}
	if (dump != NULL && !dump_width)
	{
		// The first presentation precedes every tick record, so the header always leads the file.
		const Uint32 header[] = {
			DUMP_LE32(surface->w), DUMP_LE32(surface->h),
			DUMP_LE32(main_window_tex_format->format), 0
		};
		fwrite("OTYRFRM2", 1, 8, dump);
		fwrite(header, sizeof(header), 1, dump);
		dump_width = surface->w;
		dump_height = surface->h;
	}
	if (dump != NULL && (!dump_frames || listed(dump_frames, dump_frame_count, frame_number)))
	{
		if (surface->w != dump_width || surface->h != dump_height)
		{
			// The canvas changes size between the classic UI and the wide camera.
			const Uint32 size[] = { DUMP_LE32(surface->w), DUMP_LE32(surface->h) };
			fputc('S', dump);
			fwrite(size, sizeof(size), 1, dump);
			dump_width = surface->w;
			dump_height = surface->h;
		}
		fputc('F', dump);
		const Uint64 metadata[] = { DUMP_LE64(frame_number), DUMP_LE64(frame_state()) };
		fwrite(metadata, sizeof(metadata), 1, dump);
		for (int y = 0; y < surface->h; ++y)
			fwrite((const Uint8 *)surface->pixels + y * surface->pitch, 1, surface->w, dump);
		fwrite(rgb_palette, sizeof(rgb_palette[0]), 256, dump);
	}
	if (golden && golden_crop)
	{
		// The classic camera's playfield is the classic screen's top-left 264x184; the wide camera shows it inside its
		// playfield, and a framed canvas shows the classic screen at (32, 8).
		const RenderTarget target = render_target((SDL_Surface *)surface);
		const SDL_Point at = surface == wide_display ? (SDL_Point){ VIEW_WIDE_VIEWPORT.x + RENDER_CLASSIC_VIEW.x - VIEW_WIDE_CAMERA.x, VIEW_WIDE_VIEWPORT.y + RENDER_CLASSIC_VIEW.y - VIEW_WIDE_CAMERA.y }
		                   : menu_frames_canvas(surface) ? (SDL_Point){ FRAMED_SCREEN_X, FRAMED_SCREEN_Y } : (SDL_Point){ 0, 0 };
		const bool screen = golden_crop == 2 && !view_in_gameplay();
		const int width = (screen ? CLASSIC_UI_WIDTH : RENDER_CLASSIC_VIEW.w) * target.scale;
		const int height = (screen ? CLASSIC_UI_HEIGHT : RENDER_CLASSIC_VIEW.h) * target.scale;
		if (!frame_number)
			fprintf(golden, "OTYRGLD2 %d %d %u\n", width, height, main_window_tex_format->format);
		Digest digest;
		digest_init(&digest, 160);
		for (int y = 0; y < height; ++y)
			digest_update(&digest, (const Uint8 *)surface->pixels + (at.y * target.scale + y) * surface->pitch + at.x * target.scale, width);
		digest_update(&digest, rgb_palette, sizeof(rgb_palette));
		unsigned char bytes[20]; char text[41];
		digest_final(&digest, bytes); digest_hex(bytes, 20, text);
		// Crop parity excludes frames composed with an effect that reads neighbours across the classic frame's edge
		// (wave, darkening); their wide crop legitimately differs. The marker makes each exclusion explicit.
		if (display_list_take_neighbour_effects())
			memset(text, 'e', 40);
		fprintf(golden, "F %llu %s %016llx\n", (unsigned long long)frame_number, text, (unsigned long long)frame_state());
	}
	else if (golden)
	{
		int scale = golden_classic ? render_target((SDL_Surface *)surface).scale : 1;
		if (!frame_number)
			fprintf(golden, "OTYRGLD2 %d %d %u\n", surface->w / scale, surface->h / scale, main_window_tex_format->format);
		Digest digest;
		digest_init(&digest, 160);
		Uint8 row[surface->w / scale];
		for (int y = 0; y < surface->h; y += scale)
		{
			for (int x = 0; x < surface->w; x += scale)
			{
				const Uint8 *pixel = (const Uint8 *)surface->pixels + y * surface->pitch + x;
				if (golden_classic)
					for (int dy = 0; dy < scale; ++dy)
						for (int dx = 0; dx < scale; ++dx)
							if (pixel[dy * surface->pitch + dx] != *pixel)
							{
								fprintf(stderr, "Non-uniform classic block at frame %llu (%d,%d)\n", (unsigned long long)frame_number, x, y);
								exit(EXIT_FAILURE);
							}
				row[x / scale] = *pixel;
			}
			digest_update(&digest, row, sizeof(row));
		}
		digest_update(&digest, rgb_palette, sizeof(rgb_palette));
		unsigned char bytes[20]; char text[41];
		digest_final(&digest, bytes); digest_hex(bytes, 20, text);
		fprintf(golden, "F %llu %s %016llx\n", (unsigned long long)frame_number, text, (unsigned long long)frame_state());
	}
	screenshot_due = screenshot_frames && listed(screenshot_frames, screenshot_frame_count, frame_number);
	frame_number++;

	if (frames_left > 0 && --frames_left == 0)
	{
		exit_pending = true;
		if (!in_tick)
			exit(EXIT_SUCCESS);
	}
}

static void fixture_spans(void)
{
	for (int scale = 1; scale <= 2; ++scale)
	{
		SDL_Surface *a = render_create_target(8, 4, scale), *b = render_create_target(8, 4, scale);
		RenderTarget dst = render_target(a), src = render_target(b);
		Uint8 expected[32];
		for (int i = 0; i < 32; ++i)
		{
			expected[i] = i;
			render_put(src, i, i);
		}
		render_copy_all(a, b);
		memcpy(expected + 6, expected + 13, 5);
		render_copy(a, 6, 0, b, 5, 1, 5, 1);
		for (int i = 0; i < 32; ++i)
			for (int plane = 0; plane < scale * scale; ++plane)
				if (*render_pixel(dst, i, plane) != expected[i]) abort();
		memmove(expected + 6, expected + 3, 12);
		render_copy(a, 6, 0, a, 3, 0, 12, 1);
		for (int i = 0; i < 32; ++i)
			for (int plane = 0; plane < scale * scale; ++plane)
				if (*render_pixel(dst, i, plane) != expected[i]) abort();
		render_target_ref(a)->origin = (SDL_Point){ -2, -1 };
		render_fill(a, -2, -1, 1, 1, 211);
		for (int plane = 0; plane < scale * scale; ++plane)
			if (*render_pixel(dst, 0, plane) != 211) abort();
		render_copy_all(a, b);
		for (int i = 0; i < 32; ++i)
			for (int plane = 0; plane < scale * scale; ++plane)
				if (*render_pixel(dst, i, plane) != i) abort();
		SDL_DestroySurface(a);
		SDL_DestroySurface(b);
	}
	for (int i = 0; i < 40; ++i)
	{
		SDL_Surface *surface = render_create_target(8, 4, 2);
		if (render_target(surface).scale != 2) abort();
		SDL_DestroySurface(surface);
	}
	printf("span gate: row carry, overlap, origins and target lifetime pass at both densities\n");
	exit(EXIT_SUCCESS);
}

static void fixture_background(SDL_Surface *surface, int scale)
{
	for (int y = 0; y < surface->h; ++y)
		for (int x = 0; x < surface->w; ++x)
			((Uint8 *)surface->pixels)[y * surface->pitch + x] = (x / scale + 3 * (y / scale)) & 255;
}

static void fixture_game(SDL_Surface *surface, int scale)
{
	VGAScreen = VGAScreenSeg = surface;
	game_screen = render_create_target(320, 200, scale);
	VGAScreen2 = render_create_target(320, 200, scale);
	Uint8 tiles[12][24 * 28], *map[12];
	for (int i = 0; i < 12; ++i)
	{
		for (int j = 0; j < 24 * 28; ++j)
			tiles[i][j] = (i * 17 + j * 3) & 255;
		map[i] = i % 3 ? tiles[i] : NULL;
	}
	const int positions[][2] = { {-16, -29}, {24, 0}, {-12, 185}, {300, 170} };
	for (unsigned int i = 0; i < COUNTOF(positions); ++i)
	{
		fixture_background(surface, scale);
		blit_background_row(surface, positions[i][0], positions[i][1], map);
		dev_harness_frame(surface);
		blit_background_row_blend(surface, positions[i][0], positions[i][1], map);
		dev_harness_frame(surface);
	}
	initialize_starfield();
	for (int i = 0; i < 120; ++i)
	{
		JE_clr256(surface);
		update_and_draw_starfield(surface, i % 5);
		dev_harness_frame(surface);
	}
	fixture_background(surface, scale);
	for (int i = 0; i < 8; ++i)
	{
		JE_darkenBackground(i);
		dev_harness_frame(surface);
	}
	void (*filters[])(SDL_Surface *, SDL_Surface *) = { lava_filter, water_filter, iced_blur_filter, blur_filter };
	smoothie_data[1] = 11;
	for (unsigned int i = 0; i < COUNTOF(filters); ++i)
	{
		fixture_background(surface, scale);
		fixture_background(game_screen, scale);
		for (int j = 0; j < 4; ++j)
		{
			filters[i](surface, game_screen);
			dev_harness_frame(surface);
		}
	}
	filtrationAvail = explosionTransparent = true;
	filterFade = false;
	for (int i = -16; i < 17; ++i)
	{
		fixture_background(surface, scale);
		JE_filterScreen(i % 16, i);
		dev_harness_frame(surface);
	}
	fixture_background(game_screen, scale);
	processorType = 4;
	player[0].x = 77;
	player[0].y = 123;
	for (int i = 0; i < 3; ++i)
	{
		fixture_background(surface, scale);
		starShowVGASpecialCode = i;
		JE_starShowVGA();
	}
	fixture_background(surface, scale);
	memset(superpixels, 0, sizeof(superpixels));
	JE_doSP(1, 1, 16, 3, 112);
	JE_doSP(319, 199, 16, 3, 112);
	JE_doSP(160, 100, 16, 7, 64);
	for (int i = 0; i < 20; ++i)
	{
		JE_drawSP();
		dev_harness_frame(surface);
	}
}

static void fixture_ui(SDL_Surface *surface, int scale)
{
	VGAScreen = VGAScreenSeg = surface;
	game_screen = render_create_target(320, 200, scale);
	VGAScreen2 = render_create_target(320, 200, scale);
	for (int i = 1; i <= 14; ++i)
	{
		JE_loadPic(surface, i, true);
		dev_harness_frame(surface);
	}
	JE_starlib_init();
	for (int i = 0; i < 120; ++i)
	{
		JE_starlib_main();
		dev_harness_frame(surface);
	}
	fixture_background(surface, scale);
	JE_whoa();
}

extern int JE_playRunSkipDump(Uint8 *, unsigned int);

static void fixture_details(SDL_Surface *surface, int scale)
{
	VGAScreen = VGAScreenSeg = surface;
	game_screen = render_create_target(320, 200, scale);
	VGAScreen2 = render_create_target(320, 200, scale);
	JE_loadCompShapes(&shopSpriteSheet, '1');
	mouseInactive = false;
	for (int cursor = 0; cursor < 5; ++cursor)
		for (int edge = 0; edge < 3; ++edge)
		{
			fixture_background(surface, scale);
			mouseCursor = cursor;
			mouse_x = edge == 0 ? 0 : edge == 1 ? 160 : 319;
			mouse_y = edge == 0 ? 0 : edge == 1 ? 100 : 199;
			JE_mouseStartFilter(64);
			dev_harness_frame(surface);
			JE_mouseReplace();
			dev_harness_frame(surface);
		}
	JE_initEpisode(1);
	JE_initPlayerData();
	const int ships_[] = { 1, 2, 5, 13, 14, 16, 17, SHIP_NUM };
	for (unsigned int i = 0; i < COUNTOF(ships_); ++i)
	{
		player[0].items.ship = ships_[i];
		JE_drawShipSpecs(surface, game_screen);
		dev_harness_frame(surface);
	}
	fixture_background(game_screen, scale);
	for (int i = 0; i < 5; ++i)
	{
		fixture_background(surface, scale);
		JE_scaleBitmap(surface, game_screen, i, i, 319 - i * 15, 199 - i * 10);
		dev_harness_frame(surface);
	}
	Uint8 data[] = { 0, 12, 42, 0x85, 3, 0, 98, 255, 0x80, 0, 0 };
	fixture_background(surface, scale);
	if (JE_playRunSkipDump(data, sizeof(data)) != 0)
		abort();
	dev_harness_frame(surface);
	Uint8 delta[] = { 0x84, 0, 4, 71, 0x80, 0, 0 };
	if (JE_playRunSkipDump(delta, sizeof(delta)) != 0)
		abort();
	dev_harness_frame(surface);
}

static void fixture_wipes(SDL_Surface *surface, int scale)
{
	SDL_Surface *previous = render_create_target(320, 200, scale);
	SDL_Surface *picture = render_create_target(320, 200, scale);
	fixture_background(previous, scale);
	for (int y = 0; y < picture->h; ++y)
		for (int x = 0; x < picture->w; ++x)
			((Uint8 *)picture->pixels)[y * picture->pitch + x] = (3 * (x / scale) + 5 * (y / scale)) & 255;
	for (int kind = 0; kind < 3; ++kind)
	{
		render_copy_all(surface, picture);
		for (int z = 0; z < (kind == 2 ? 319 : 200); ++z)
		{
			render_wipe_step(surface, previous, picture, "UVR"[kind], z);
			dev_harness_frame(surface);
		}
	}
}

static void fixture_companions(void)
{
	const struct { const char *name; bool accepted, override; Uint8 hd[8]; } cases[] = {
		{ "nearest", true, false, { 0x21, 0x21, 0, 0, 0x21, 0x21, 0, 0 } },
		{ "trim-hue", true, false, { 0x91, 0, 0, 0, 0x91, 0x91, 0, 0 } },
		{ "mask-only", true, false, { 0x21, 0, 0, 0, 0x21, 0x21, 0, 0 } },
		{ "override", true, true, { 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8 } },
		{ "override-mismatch", true, true, { 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8 } },
		{ "extra-mask", false, false, {0} }, { "bad-mask", false, false, {0} },
		{ "mismatch", false, false, {0} }, { "dimensions", false, false, {0} },
		{ "reserved-flags", false, false, {0} }, { "v1", false, false, {0} },
		{ "offset", false, false, {0} }, { "truncated", false, false, {0} },
		{ "missing", false, false, {0} }
	};
	const Uint8 original[] = {0x21, 0}, mask[] = {1, 0};
	bool saved_art = hd_art_enabled;
	for (unsigned int i = 0; i < COUNTOF(cases); ++i)
	{
		char name[64];
		snprintf(name, sizeof(name), "%s.dat", cases[i].name);
		RenderImage image = {0};
		render_image_init(&image, 2, 1, original, mask);
		HDBank *bank = hd_bank_open(get_user_directory(), name, 2);
		if (hd_bank_apply(bank, 0, 1, &image) != cases[i].accepted ||
		    image.content_override != cases[i].override)
			abort();
		if (!cases[i].accepted && hd_bank_apply(bank, 0, 1, &image))
			abort();
		for (int scale = 1; scale <= 2; ++scale)
		{
			SDL_Surface *surface = render_create_target(2, 1, scale);
			RenderTarget target = render_target(surface);
			for (int art = 0; art <= 1; ++art)
				for (int effect = RENDER_COPY; effect <= RENDER_FILTER; ++effect)
				{
					hd_art_enabled = art;
					render_fill(surface, 0, 0, 2, 1, 0x65);
					render_blit(surface, 0, 0, &image, effect, 0x30, 0, true);
					bool use_hd = cases[i].accepted && (cases[i].override || (art && scale == 2));
					for (int y = 0; y < scale; ++y)
						for (int x = 0; x < 2 * scale; ++x)
						{
							Uint8 source = use_hd ? cases[i].hd[(y * 2 / scale) * 4 + x * 2 / scale] : original[x / scale];
							Uint8 expected = 0x65;
							if (source)
								switch (effect)
								{
								case RENDER_COPY: expected = source; break;
								case RENDER_BLEND: expected = (source & 240) | (((source & 15) + 5) / 2); break;
								case RENDER_HV: case RENDER_HV_UNSAFE: case RENDER_FILTER: expected = 0x30 | (source & 15); break;
								case RENDER_HV_BLEND: expected = 0x30 | (((source & 15) + 5) / 2); break;
								case RENDER_DARK: expected = 0x62; break;
								case RENDER_BLACK: expected = 0; break;
								}
							if (render_row(target, 0, y)[x] != expected) abort();
						}
				}
			SDL_DestroySurface(surface);
		}
		hd_bank_close(bank);
		render_image_free(&image);
	}
	hd_art_enabled = saved_art;
	printf("THD2 v2: 14 file/record cases, both densities, both art settings and all effects pass\n");
	exit(EXIT_SUCCESS);
}

static void fixture_integrity(void)
{
	char vector_directory[1024];
	snprintf(vector_directory, sizeof(vector_directory), "%s/vectors", get_user_directory());
	const unsigned int offsets[] = {0, 1, 7}, lengths[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 63, 64, 65, 257, 4096};
	Uint8 storage[4103];
	for (unsigned int i = 0; i < COUNTOF(offsets); ++i)
	{
		for (unsigned int j = 0; j < COUNTOF(lengths); ++j)
		{
			char name[64];
			snprintf(name, sizeof(name), "%u-%u.hd2", offsets[i], lengths[j]);
			for (unsigned int k = 0; k < lengths[j]; ++k)
				storage[offsets[i] + k] = k * 37 + 11;
			if (hd_integrity_check(vector_directory, name, storage + offsets[i], lengths[j]))
				abort();
		}
		char name[64];
		snprintf(name, sizeof(name), "%u-standard.hd2", offsets[i]);
		memcpy(storage + offsets[i], "123456789", 9);
		if (hd_integrity_check(vector_directory, name, storage + offsets[i], 9))
			abort();
	}
	printf("CRC-32: 72 zlib vectors, aligned/unaligned blocks and tails pass\n");
	const struct { const char *name; bool accepted; } cases[] = {
		{ "fresh", true }, { "tampered", false }, { "unindexed", false },
		{ "wrong-size", false }, { "missing-index", false }, { "bad-index", false }, { "foreign-index", false }
	};
	const Uint8 original[] = {0x21, 0x21}, mask[] = {1, 1};
	const HDUiPiece piece = {0, 1, 2, 1};
	const char *saved_overlay = hd_overlay_dir;
	Digest digest;
	Uint8 identity[32];
	digest_init(&digest, 256);
	digest_update(&digest, "original-source", strlen("original-source"));
	digest_final(&digest, identity);
	for (unsigned int i = 0; i < COUNTOF(cases); ++i)
	{
		char directory[1024];
		snprintf(directory, sizeof(directory), "%s/%s", get_user_directory(), cases[i].name);
		hd_overlay_dir = NULL;
		RenderImage image = {0};
		render_image_init(&image, 2, 1, original, mask);
		HDBank *bank = hd_bank_open(directory, "case.dat", 2);
		if ((bank != NULL) != cases[i].accepted || hd_bank_apply(bank, 0, 1, &image) != cases[i].accepted)
			abort();
		if ((image.hd_pixels != NULL) != cases[i].accepted || (image.hd_pixels && image.hd_pixels[0] != 0x91))
			abort();
		hd_bank_close(bank);
		render_image_free(&image);
		hd_overlay_dir = directory;
		const char *names[] = {"hud2046.hd2", "menu2046.hd2"};
		for (unsigned int j = 0; j < COUNTOF(names); ++j)
		{
			RenderImage art = {0};
			if (hd_ui_load(names[j], identity, &piece, 1, &art) != cases[i].accepted)
				abort();
			if ((art.hd_pixels != NULL) != cases[i].accepted || (art.hd_pixels && (!art.content_override || art.hd_pixels[0] != 0x91)))
				abort();
			render_image_free(&art);
		}
	}
	hd_overlay_dir = saved_overlay;
	printf("THD2 integrity: 7 packs / 21 files, ordinary and both kind-8 companions pass\n");
	exit(EXIT_SUCCESS);
}

#include "dev_i18n.inc"
#include "dev_cubes.inc"
#include "dev_planes.inc"
#include "dev_pack.inc"

void dev_harness_raster(void)
{
	if (!strcmp(getenv("OPENTYRIAN_RASTER_TEST"), "i18n-font")) fixture_i18n_font();
	if (!strcmp(getenv("OPENTYRIAN_RASTER_TEST"), "i18n-story")) fixture_i18n_story();
	if (!strcmp(getenv("OPENTYRIAN_RASTER_TEST"), "i18n-cubes") ||
	    !strcmp(getenv("OPENTYRIAN_RASTER_TEST"), "i18n-cubes-smoke")) fixture_i18n_cubes();
	if (getenv("OPENTYRIAN_KERNEL_TEST")) fixture_kernels();
	if (strcmp(getenv("OPENTYRIAN_RASTER_TEST"), "clock") == 0)
	{
		gameplay_clock_fixture();
		exit(EXIT_SUCCESS);
	}
	if (strcmp(getenv("OPENTYRIAN_RASTER_TEST"), "display-list") == 0)
	{
		display_list_fixture();
		exit(EXIT_SUCCESS);
	}
	if (strcmp(getenv("OPENTYRIAN_RASTER_TEST"), "integrity") == 0)
		fixture_integrity();
	if (strcmp(getenv("OPENTYRIAN_RASTER_TEST"), "companions") == 0)
		fixture_companions();
	if (strcmp(getenv("OPENTYRIAN_RASTER_TEST"), "spans") == 0)
		fixture_spans();
	if (strcmp(getenv("OPENTYRIAN_RASTER_TEST"), "frames") == 0)
		fixture_frames();
	if (strcmp(getenv("OPENTYRIAN_RASTER_TEST"), "planes") == 0)
		fixture_planes();
	if (strcmp(getenv("OPENTYRIAN_RASTER_TEST"), "planes-pack") == 0)
		fixture_planes_pack();
	if (strcmp(getenv("OPENTYRIAN_RASTER_TEST"), "pack") == 0)
		fixture_pack();
	const char *density = getenv("OPENTYRIAN_RASTER_SCALE");
	const int scale = density ? atoi(density) : 1;
	if (scale != 1 && scale != 2)
		abort();
	SDL_Surface *surface = render_create_target(320, 200, scale);
	fixture_surface = surface;
	const char *group = getenv("OPENTYRIAN_RASTER_TEST");
	if (strcmp(group, "game") == 0)
	{
		fixture_game(surface, scale);
		goto finished;
	}
	if (strcmp(group, "ui") == 0)
	{
		fixture_ui(surface, scale);
		goto finished;
	}
	if (strcmp(group, "wipes") == 0)
	{
		fixture_wipes(surface, scale);
		goto finished;
	}
	if (strcmp(group, "details") == 0)
	{
		fixture_details(surface, scale);
		goto finished;
	}
	if (strcmp(group, "destruct") == 0)
	{
		VGAScreen = VGAScreenSeg = surface;
		game_screen = render_create_target(320, 200, scale);
		VGAScreen2 = render_create_target(320, 200, scale);
		dev_harness_destruct();
		goto finished;
	}
	if (strcmp(group, "custom") == 0)
	{
		JE_loadExtraShapes();
		if (!extraAvail || !extraShapes.count)
			abort();
		Sprite2_array reference = {0};
		JE_loadCompShapes(&reference, '$');
		if (reference.count != extraShapes.count)
			abort();
		bool selected = false;
		for (unsigned int ship = 1; ship <= 10; ++ship)
			if (extraShips[(ship - 1) * 15] > 7 && extraShips[(ship - 1) * 15] <= 15)
			{
				Sprite2_array *sheet = NULL;
				JE_SGr(ship, &sheet);
				if (sheet != &extraShapes)
					abort();
				selected = true;
			}
		if (!selected)
			abort();
		for (unsigned int i = 0; i < reference.count; ++i)
			if (memcmp(reference.images[i].pixels, extraShapes.images[i].pixels, 24 * 28) ||
			    memcmp(reference.images[i].coverage, extraShapes.images[i].coverage, 24 * 28))
				abort();
		for (unsigned int mode = 0; mode < 2; ++mode)
		{
			fixture_background(surface, scale);
			for (unsigned int i = 1; i <= extraShapes.count; ++i)
				if (mode)
					blit_sprite2_blend(surface, (i * 23) % 340 - 10, (i * 31) % 220 - 10, extraShapes, i);
				else
					blit_sprite2(surface, (i * 23) % 340 - 10, (i * 31) % 220 - 10, extraShapes, i);
			dev_harness_frame(surface);
		}
		free_sprite2s(&reference);
		free_sprite2s(&extraShapes);
		goto finished;
	}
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
finished:
	printf("raster fixtures: %llu frames at %dx%d\n", (unsigned long long)frame_number, surface->w, surface->h);
	if (dump)
		fclose(dump);
	exit(EXIT_SUCCESS);
}

#endif
