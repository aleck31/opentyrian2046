/*
 * OpenTyrian: A modern cross-platform port of Tyrian
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the
 * GNU General Public License as published by the Free Software Foundation; either version 2 of the
 * License, or (at your option) any later version.
 */
#ifndef DEV_HARNESS_H
#define DEV_HARNESS_H

// Development harness for deterministic demo replays and frame dumps; compiled only with OPENTYRIAN_DEV_HARNESS.
// Environment: OPENTYRIAN_SEED=n, OPENTYRIAN_DEMO=1..5, OPENTYRIAN_FAST=1 (virtual clock),
// OPENTYRIAN_DUMP=file (OTYRFRM2 indices/palette/state records), OPENTYRIAN_FRAMES=n, OPENTYRIAN_CONFIG_DIR=directory.
#ifdef OPENTYRIAN_DEV_HARNESS

#include "opentyr.h"

#include <stdbool.h>

void dev_harness_init(void);
bool dev_harness_start_demo(void);
void dev_harness_demo_end(void);
bool dev_harness_fast(void);
Uint32 dev_harness_ticks(void);
void dev_harness_advance_to(Uint32 ticks);
void dev_harness_advance_step(Uint64 period_ns);
void dev_harness_render_stall(void);
// Composition stall per replayed scene, and a pending history every tick, for overload gates.
void dev_harness_replay_stall(void);
bool dev_harness_force_history(void);
// OPENTYRIAN_VIEW_SWITCH lists tick ordinals at whose start the camera switches.
bool dev_harness_view_switch_due(void);
// OPENTYRIAN_NO_OVERLAYS: crop gates draw neither HUD art over the playfield nor playfield overlays.
bool dev_harness_hide_hud(void);
void dev_harness_tick_begin(void);
void dev_harness_tick_end(void);
void dev_harness_frame(const SDL_Surface *surface);
void dev_harness_raster(void);

#endif

#endif
