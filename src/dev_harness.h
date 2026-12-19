/*
 * OpenTyrian: A modern cross-platform port of Tyrian
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the
 * GNU General Public License as published by the Free Software Foundation; either version 2 of the
 * License, or (at your option) any later version.
 */
#ifndef DEV_HARNESS_H
#define DEV_HARNESS_H

// Development-only demo/session replay, indexed frame/tick digests, and raster fixtures, controlled by the OPENTYRIAN_* environment variables.
#ifdef OPENTYRIAN_DEV_HARNESS

#include "opentyr.h"

#include <stdbool.h>

void dev_harness_init(void);
bool dev_harness_start_demo(void);
bool dev_harness_start_session(void);
void dev_harness_network_options(void);
bool dev_harness_start_network_session(void);
void dev_harness_session_options(void);
void dev_harness_session_configure(void);
bool dev_harness_perf_active(void);
void dev_harness_perf_configure(void);
// Opt-in replay counters accept concurrent calls from disjoint rendering bands.
extern bool dev_harness_profile_ops;
void dev_harness_profile_op(unsigned op, unsigned layer, unsigned kernel, Uint64 started);
void dev_harness_profile_tick(const double phases[4]);
void dev_harness_profile_burst(unsigned int ticks, Uint64 dropped_ns);
bool dev_harness_session_active(void);
const char *dev_harness_session_menu(void);
Uint64 dev_harness_frame_number(void);
void dev_harness_player_keys(unsigned int player_number);
void dev_harness_record_action(void);
void dev_harness_modal_begin(const char *name);
void dev_harness_modal_end(void);
void dev_harness_cube_poll(int menu, int selection, int scroll, int rows, bool translated, bool presented);
void dev_harness_menu_poll(const char *name, int menu, int selection);
void dev_harness_setup_poll(int menu, int selection, int picker, int picker_selection, int picker_count);
// Front-end screens (title, menus.c, Load Game, High Scores) publish what waits for input: screen, page and selection.
void dev_harness_screen_poll(const char *screen, int page, int selection);
// Runs before each JE_loadMap of a game; OPENTYRIAN_SAVE_TEST=retry reports the state there.
void dev_harness_level_begin(void);
bool dev_harness_service_events(bool clear_new);
void dev_harness_demo_end(void);
bool dev_harness_fast(void);
bool dev_harness_seeded(void);  // OPENTYRIAN_SEED given: also fixes the wall clock
bool dev_harness_present(bool normal, bool capped);
Uint32 dev_harness_ticks(void);
void dev_harness_advance_to(Uint32 ticks);
void dev_harness_advance_step(Uint64 period_ns);
void dev_harness_render_stall(void);
// Composition stall per replayed scene, and a pending history every tick, for overload gates.
void dev_harness_replay_stall(void);
bool dev_harness_force_history(void);
// OPENTYRIAN_NO_OVERLAYS: crop gates draw neither HUD art over the playfield nor playfield overlays.
bool dev_harness_hide_hud(void);
void dev_harness_tick_begin(void);
void dev_harness_tick_end(void);
void dev_harness_frame(const SDL_Surface *surface);
// OPENTYRIAN_SCREENSHOT=DIR with OPENTYRIAN_SCREENSHOT_FRAMES=LIST: the path for the window output of the presentation
// just recorded, if listed.
bool dev_harness_screenshot(char *path, size_t size);
void dev_harness_raster(void);

#endif

#endif
