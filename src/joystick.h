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
#ifndef JOYSTICK_H
#define JOYSTICK_H

#include "opentyr.h"
#include "config_file.h"
#include "keyboard.h"

#ifdef WITH_SDL3
#include <SDL3/SDL.h>
#else
#ifdef WITH_SDL
#include <SDL.h>
#else
#include <SDL2/SDL.h>
#endif
#endif

typedef enum
{
	NONE,
	AXIS,
	BUTTON,
	HAT,
	TRIGGER  // a gamepad trigger through SDL's mapping, num an SDL_GamepadAxis; "LT" and "RT" in the configuration
}
Joystick_assignment_types;

typedef struct
{
	Joystick_assignment_types type;
	int num;

	// if hat
	bool x_axis; // else y_axis

	// if hat or axis
	bool negative_axis; // else positive
}
Joystick_assignment;

// A joystick's assignments are the four directions, then the actions; action[a] and action_pressed[a] come from
// assignment[JOY_ASSIGNMENT(a)], so action[JOY_SUPERBOMB] reads assignment[10], except on a sidekick_superbomb pad.
enum { JOY_UP, JOY_RIGHT, JOY_DOWN, JOY_LEFT, JOY_DIRECTIONS };
typedef enum
{
	JOY_FIRE, JOY_CHANGE_FIRE, JOY_LEFT_SIDEKICK, JOY_RIGHT_SIDEKICK, JOY_MENU, JOY_PAUSE, JOY_SUPERBOMB,
	JOY_ACTIONS
}
JoystickAction;
#define JOY_ASSIGNMENT(action) (JOY_DIRECTIONS + (action))

typedef struct
{
	SDL_Joystick *handle;
	SDL_Gamepad *gamepad;  // when SDL maps the joystick as a gamepad, for its triggers

	Joystick_assignment assignment[JOY_DIRECTIONS + JOY_ACTIONS][2];

	bool analog;
	int sensitivity, threshold;

	signed int x, y;
	int analog_direction[JOY_DIRECTIONS];
	bool direction[JOY_DIRECTIONS], direction_pressed[JOY_DIRECTIONS]; // (_pressed, for emulating key presses)

	bool confirm, cancel;
	bool action[JOY_ACTIONS], action_pressed[JOY_ACTIONS];
	// No super-bomb action of its own, as its defaults or the move to them left it: the sidekick actions drop bombs,
	// as in the original. Saved as `sidekick bombs`; an input on the super-bomb row ends it.
	bool sidekick_superbomb;

	Uint32 joystick_delay;
	bool input_pressed;

	// LB and RB switch the arcade guns' weapons and Y the sidekicks: the buttons SDL maps to them, or -1, and their
	// presses since the last poll
	int switch_button[3];
	bool switch_held[3], switch_pressed[3];
}
Joystick;

extern int joystick_repeat_delay;
extern bool joydown;
extern bool ignore_joystick;
extern int joysticks;
extern Joystick *joystick;

int joystick_axis_reduce(int j, int value);
bool joystick_analog_angle(int j, float *angle);

void poll_joystick(int j);
void poll_joysticks(void);

// Two-player devices: the connected gamepads first, then other joysticks with two axes and four buttons, then the
// keyboard, then the mouse. A new two-player game, a loaded one and every joystick connection or disconnection during
// one apply it.
void resolve_input_devices(void);

void init_joysticks(void);
void deinit_joysticks(void);
#ifdef WITH_SDL3
void refresh_joysticks(void);
#endif

void reset_joystick_assignments(int j);
// The joystick menu's assignment of an input to row a: an input the row has comes off it, else it takes an empty slot
// or the oldest one. The super bomb shares no input with another row: the row assigned last keeps it.
void assign_joystick_input(int j, uint a, const Joystick_assignment *input);
bool load_joystick_assignments(Config* config, int j);
bool save_joystick_assignments(Config* config, int j);

void joystick_assignments_to_string(char *buffer, size_t buffer_len, const Joystick_assignment *assignments);

bool detect_joystick_assignment(int j, Joystick_assignment *assignment);
bool joystick_assignment_cmp(const Joystick_assignment *, const Joystick_assignment *);

#endif /* JOYSTICK_H */
