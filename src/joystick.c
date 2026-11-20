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
#include "joystick.h"

#include "config.h"
#include "config_file.h"
#include "file.h"
#include "keyboard.h"
#include "nortsong.h"
#include "opentyr.h"
#include "params.h"
#include "varz.h"
#include "video.h"

#include <assert.h>
#include <ctype.h>
#include <string.h>

#ifndef LC_ALL_MASK
#define LC_ALL_MASK ((int)(~0))
#endif

#if defined(_MSC_VER) && __STDC_WANT_SECURE_LIB__
#define sscanf(a, ...) sscanf_s(a, __VA_ARGS__)
#endif

int joystick_axis_threshold(int j, int value);
int check_assigned(const Joystick *joy, const Joystick_assignment assignment[2]);

const char * assignment_to_code(const Joystick_assignment *assignment);
void code_to_assignment(Joystick_assignment *assignment, const char *buffer);

int joystick_repeat_delay = 300; // milliseconds, repeat delay for buttons
bool joydown = false;            // any joystick buttons down, updated by poll_joysticks()
bool ignore_joystick = false;

int joysticks = 0;
Joystick *joystick = NULL;

static const int joystick_analog_max = 32767;

// eliminates axis movement below the threshold
int joystick_axis_threshold(int j, int value)
{
	assert(j < joysticks);
	
	bool negative = value < 0;
	if (negative)
		value = -value;
	
	if (value <= joystick[j].threshold * 1000)
		return 0;
	
	value -= joystick[j].threshold * 1000;
	
	return negative ? -value : value;
}

// converts joystick axis to sane Tyrian-usable value (based on sensitivity)
int joystick_axis_reduce(int j, int value)
{
	assert(j < joysticks);
	
	value = joystick_axis_threshold(j, value);
	
	if (value == 0)
		return 0;
	
	return value / (3000 - 200 * joystick[j].sensitivity);
}

// converts analog joystick axes to an angle
// returns false if axes are centered (there is no angle)
bool joystick_analog_angle(int j, float *angle)
{
	assert(j < joysticks);
	
	float x = joystick_axis_threshold(j, joystick[j].x), y = joystick_axis_threshold(j, joystick[j].y);
	
	if (x != 0)
	{
		*angle += atanf(-y / x);
		*angle += (x < 0) ? -M_PI_2 : M_PI_2;
		return true;
	}
	else if (y != 0)
	{
		*angle += y < 0 ? M_PI : 0;
		return true;
	}
	
	return false;
}

/* gives back value 0..joystick_analog_max indicating that one of the assigned
 * buttons has been pressed or that one of the assigned axes/hats has been moved
 * in the assigned direction
 */
int check_assigned(const Joystick *joy, const Joystick_assignment assignment[2])
{
	SDL_Joystick *const joystick_handle = joy->handle;
	int result = 0;
	
	for (int i = 0; i < 2; i++)
	{
		int temp = 0;
		
		switch (assignment[i].type)
		{
		case NONE:
			continue;
			
		case AXIS:
#ifdef WITH_SDL3
            temp = SDL_GetJoystickAxis(joystick_handle, assignment[i].num);
#else
			temp = SDL_JoystickGetAxis(joystick_handle, assignment[i].num);
#endif

			if (assignment[i].negative_axis)
				temp = -temp;
			break;
		
		case BUTTON:
#ifdef WITH_SDL3
            temp = SDL_GetJoystickButton(joystick_handle, assignment[i].num) == 1 ?
                joystick_analog_max : 0;
#else
			temp = SDL_JoystickGetButton(joystick_handle, assignment[i].num) == 1 ? joystick_analog_max : 0;
#endif
			break;
		
		case HAT:
#ifdef WITH_SDL3
            temp = SDL_GetJoystickHat(joystick_handle, assignment[i].num);
#else
			temp = SDL_JoystickGetHat(joystick_handle, assignment[i].num);
#endif

			if (assignment[i].x_axis)
				temp &= SDL_HAT_LEFT | SDL_HAT_RIGHT;
			else
				temp &= SDL_HAT_UP | SDL_HAT_DOWN;
			
			if (assignment[i].negative_axis)
				temp &= SDL_HAT_LEFT | SDL_HAT_UP;
			else
				temp &= SDL_HAT_RIGHT | SDL_HAT_DOWN;
			
			temp = temp ? joystick_analog_max : 0;
			break;

		case TRIGGER:
			// 0 at rest to SDL_JOYSTICK_AXIS_MAX fully pulled, whatever range the driver reports
			temp = joy->gamepad ? SDL_GetGamepadAxis(joy->gamepad, (SDL_GamepadAxis)assignment[i].num) : 0;
			break;
		}
		
		if (temp > result)
			result = temp;
	}
	
	return result;
}

// updates joystick state
void poll_joystick(int j)
{
	assert(j < joysticks);
	
	if (joystick[j].handle == NULL)
		return;

#ifdef WITH_SDL3
    SDL_UpdateJoysticks();
#else
	SDL_JoystickUpdate();
#endif

	// indicates that a direction/action was pressed since last poll
	joystick[j].input_pressed = false;
	
	// indicates that an direction/action has been held long enough to fake a repeat press
	bool repeat = joystick[j].joystick_delay < SDL_GetTicks();
	
	// update direction state
	for (uint d = 0; d < COUNTOF(joystick[j].direction); d++)
	{
		bool old = joystick[j].direction[d];
		
		joystick[j].analog_direction[d] = check_assigned(&joystick[j], joystick[j].assignment[d]);
		joystick[j].direction[d] = joystick[j].analog_direction[d] > (joystick_analog_max / 2);
		joydown |= joystick[j].direction[d];
		
		joystick[j].direction_pressed[d] = joystick[j].direction[d] && (!old || repeat);
		joystick[j].input_pressed |= joystick[j].direction_pressed[d];
	}
	
	joystick[j].x = -joystick[j].analog_direction[3] + joystick[j].analog_direction[1];
	joystick[j].y = -joystick[j].analog_direction[0] + joystick[j].analog_direction[2];
	
	// update action state
	for (uint d = 0; d < COUNTOF(joystick[j].action); d++)
	{
		bool old = joystick[j].action[d];
		
		joystick[j].action[d] = d == JOY_SUPERBOMB && joystick[j].sidekick_superbomb
		                        ? joystick[j].action[JOY_LEFT_SIDEKICK] || joystick[j].action[JOY_RIGHT_SIDEKICK]
		                        : check_assigned(&joystick[j], joystick[j].assignment[JOY_ASSIGNMENT(d)]) > (joystick_analog_max / 2);
		joydown |= joystick[j].action[d];
		
		joystick[j].action_pressed[d] = joystick[j].action[d] && (!old || repeat);
		joystick[j].input_pressed |= joystick[j].action_pressed[d];
	}

	// In menus fire and pause confirm, change fire and menu go back: A/Start and B/Back on a gamepad
	joystick[j].confirm = joystick[j].action[JOY_FIRE] || joystick[j].action[JOY_PAUSE];
	joystick[j].cancel = joystick[j].action[JOY_CHANGE_FIRE] || joystick[j].action[JOY_MENU];
	
	// if new input, reset press-repeat delay
	if (joystick[j].input_pressed)
		joystick[j].joystick_delay = (Uint32)(SDL_GetTicks() + joystick_repeat_delay);

#ifdef WITH_SDL3
	// A switch button that an action is assigned to stays that action's.
	for (uint b = 0; b < COUNTOF(joystick[j].switch_button); ++b)
	{
		const int button = joystick[j].switch_button[b];
		bool held = button >= 0 && SDL_GetJoystickButton(joystick[j].handle, button);
		for (uint a = 0; held && a < COUNTOF(joystick[j].assignment); ++a)
			for (uint i = 0; i < COUNTOF(joystick[j].assignment[a]); ++i)
				held &= joystick[j].assignment[a][i].type != BUTTON || joystick[j].assignment[a][i].num != button;
		joystick[j].switch_pressed[b] = held && !joystick[j].switch_held[b];
		joystick[j].switch_held[b] = held;
	}
#endif
}

// updates all joystick states
void poll_joysticks(void)
{
	joydown = false;
	
	for (int j = 0; j < joysticks; j++)
		poll_joystick(j);
}

// Whether a joystick that SDL doesn't map as a gamepad can still steer a ship: two axes and four buttons, as arcade
// sticks and generic HID pads have; devices without sticks never take a player.
static bool joystick_like(int j)
{
	return SDL_GetNumJoystickAxes(joystick[j].handle) >= 2 && SDL_GetNumJoystickButtons(joystick[j].handle) >= 4;
}

// Two-player devices: the connected gamepads in order, then other joysticks with sticks, then the keyboard, then the mouse
void resolve_input_devices(void)
{
	unsigned int assigned = 0;
	for (int pass = 0; pass < 2; ++pass)
		for (int j = 0; j < joysticks && assigned < COUNTOF(inputDevice); ++j)
			if (pass == 0 ? joystick[j].gamepad != NULL : joystick[j].gamepad == NULL && joystick_like(j))
				inputDevice[assigned++] = 3 + j;
	for (JE_byte device = 1; assigned < COUNTOF(inputDevice); ++device)  // 1 keyboard, 2 mouse
		inputDevice[assigned++] = device;
}

static void find_switch_buttons(int j);

// Removes the input from assignment row a; false when the row didn't have it
static bool drop_input(int j, uint a, const Joystick_assignment *input)
{
	bool had = false;
	for (uint i = 0; i < COUNTOF(joystick[j].assignment[a]); ++i)
		if (joystick_assignment_cmp(input, &joystick[j].assignment[a][i]))
		{
			joystick[j].assignment[a][i].type = NONE;
			had = true;
		}
	return had;
}

static bool superbomb_unassigned(int j)
{
	const Joystick_assignment *bomb = joystick[j].assignment[JOY_ASSIGNMENT(JOY_SUPERBOMB)];
	return bomb[0].type == NONE && bomb[1].type == NONE;
}

void assign_joystick_input(int j, uint a, const Joystick_assignment *input)
{
	if (drop_input(j, a, input))
		return;

	const uint bomb = JOY_ASSIGNMENT(JOY_SUPERBOMB);
	for (uint other = 0; other < COUNTOF(joystick[j].assignment); ++other)
		if (other != a && (a == bomb || other == bomb))
			drop_input(j, other, input);
	if (a == bomb)
		joystick[j].sidekick_superbomb = false;

	Joystick_assignment *row = joystick[j].assignment[a];
	const uint slots = COUNTOF(joystick[j].assignment[a]);
	for (uint i = 0; i < slots; ++i)
		if (row[i].type == NONE)
		{
			row[i] = *input;
			return;
		}
	memmove(&row[0], &row[1], (slots - 1) * sizeof(*row));
	row[slots - 1] = *input;
}

// opens all joysticks found and loads their assignments
static void open_joysticks(void)
{
#ifdef WITH_SDL3
    SDL_JoystickID *joyIDs = SDL_GetJoysticks(&joysticks);
#else
    SDL_JoystickEventState(SDL_IGNORE);

    joysticks = SDL_NumJoysticks();
#endif

	joystick = malloc(joysticks * sizeof(*joystick));

	// Only the joysticks that open count: a device's number is its place among them.
	const int listed = joysticks;
	joysticks = 0;
	for (int k = 0; k < listed; k++)
	{
		const int j = joysticks;
		memset(&joystick[j], 0, sizeof(*joystick));

#ifdef WITH_SDL3
        joystick[j].handle = SDL_OpenJoystick(joyIDs[k]);
        joystick[j].gamepad = joystick[j].handle && SDL_IsGamepad(joyIDs[k]) ? SDL_OpenGamepad(joyIDs[k]) : NULL;
#else
		joystick[j].handle = SDL_JoystickOpen(k);
#endif

		if (joystick[j].handle == NULL)
			SDL_Log("joystick %d of %d not opened: %s", k + 1, listed, SDL_GetError());
		else
		{
			++joysticks;
#ifdef WITH_SDL3
            _fprintf(stdout, "joystick detected: %s ", SDL_GetJoystickName(joystick[j].handle));
#else
#ifdef WITH_SDL1
            _fprintf(stdout, "joystick detected: %s ", SDL_JoystickName(k));
#else
			_fprintf(stdout, "joystick detected: %s ", SDL_JoystickName(joystick[j].handle));
#endif
#endif

			_fprintf(stdout, "(%d axes, %d buttons, %d hats)\n",
#ifdef WITH_SDL3
                   SDL_GetNumJoystickAxes(joystick[j].handle),
                   SDL_GetNumJoystickButtons(joystick[j].handle),
                   SDL_GetNumJoystickHats(joystick[j].handle));
#else
                   SDL_JoystickNumAxes(joystick[j].handle),
                   SDL_JoystickNumButtons(joystick[j].handle),
			       SDL_JoystickNumHats(joystick[j].handle));
#endif

#if defined(WITH_SDL3) && (defined(ANDROID) || defined(__ANDROID__))
			SDL_Log("joystick %d: %s (%d axes, %s)", j + 1, SDL_GetJoystickName(joystick[j].handle), SDL_GetNumJoystickAxes(joystick[j].handle),
			        joystick[j].gamepad ? "gamepad" : "not a gamepad");
#endif

			// The defaults first, which tell whether the pad has a super-bomb action of its own; saved ones replace them.
			reset_joystick_assignments(j);
			load_joystick_assignments(&opentyrian_config, j);
			find_switch_buttons(j);
		}
	}

#ifdef WITH_SDL3
	SDL_free(joyIDs);
#endif

	if (joysticks == 0)
    {
        _fprintf(stdout, "no joysticks detected\n");
    }
}

// saves assignments of and closes all open joysticks
static void close_joysticks(void)
{
	for (int j = 0; j < joysticks; j++)
	{
		if (joystick[j].handle != NULL)
		{
			save_joystick_assignments(&opentyrian_config, j);

#ifdef WITH_SDL3
            SDL_CloseGamepad(joystick[j].gamepad);
            SDL_CloseJoystick(joystick[j].handle);
#else
			SDL_JoystickClose(joystick[j].handle);
#endif
		}
	}

	free(joystick);
	joystick = NULL;
	joysticks = 0;
}

// initializes SDL joystick system and loads assignments for joysticks found
void init_joysticks(void)
{
	if (ignore_joystick)
		return;

#if defined(WITH_SDL3) && (defined(ANDROID) || defined(__ANDROID__))
	// TV remotes and keypads without sticks stay keyboard input instead of taking joystick slots
	SDL_SetHint(SDL_HINT_TV_REMOTE_AS_JOYSTICK, "0");
#endif

#ifdef WITH_SDL3
    if (SDL_InitSubSystem(SDL_INIT_JOYSTICK) == false)
#else
	if (SDL_InitSubSystem(SDL_INIT_JOYSTICK))
#endif
	{
		_fprintf(stderr, "warning: failed to initialize joystick system: %s\n", SDL_GetError());
		ignore_joystick = true;
		return;
	}

	open_joysticks();
}

// deinitializes SDL joystick system and saves joystick assignments
void deinit_joysticks(void)
{
	if (ignore_joystick)
		return;

	close_joysticks();

	SDL_QuitSubSystem(SDL_INIT_JOYSTICK);
}

#ifdef WITH_SDL3
// re-enumerates joysticks after one was connected or disconnected
void refresh_joysticks(void)
{
	if (ignore_joystick)
		return;

	close_joysticks();
	open_joysticks();
	// A two-player game gives its players the gamepads connected now; a player's own choice holds until the next change.
	if (twoPlayerMode)
		resolve_input_devices();
}
#endif

// SDL3 ports without fixed console buttons take gamepad defaults from SDL's gamepad mapping
#if defined(WITH_SDL3) && !defined(__PS2__) && !defined(VITA) && !defined(PSP) && !defined(__3DS__)
#define GAMEPAD_MAPPED_DEFAULTS

// Gamepad buttons for fire, change fire, menu, pause and super bomb: A, B, Back, Start and X. The triggers fire the
// sidekicks, and LB and RB switch the guns and Y the sidekicks (find_switch_buttons).
static const SDL_GamepadButton default_gamepad_buttons[5] =
{
	SDL_GAMEPAD_BUTTON_SOUTH,
	SDL_GAMEPAD_BUTTON_EAST,
	SDL_GAMEPAD_BUTTON_BACK,
	SDL_GAMEPAD_BUTTON_START,
	SDL_GAMEPAD_BUTTON_WEST,
};
static const JoystickAction default_gamepad_actions[5] = { JOY_FIRE, JOY_CHANGE_FIRE, JOY_MENU, JOY_PAUSE, JOY_SUPERBOMB };

// A, B, LB, RB, Back and Start for the first six actions: the defaults of earlier versions, and today's for a gamepad whose
// triggers SDL doesn't map
static const SDL_GamepadButton shoulder_gamepad_buttons[6] =
{
	SDL_GAMEPAD_BUTTON_SOUTH,
	SDL_GAMEPAD_BUTTON_EAST,
	SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
	SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
	SDL_GAMEPAD_BUTTON_BACK,
	SDL_GAMEPAD_BUTTON_START,
};

// The joystick buttons SDL's gamepad mapping gives these gamepad buttons, -1 for any that isn't a plain button.
// False when the joystick has no mapping.
static bool mapped_buttons(int j, const SDL_GamepadButton *wanted, uint n, int *buttons)
{
	SDL_JoystickID id = SDL_GetJoystickID(joystick[j].handle);
	if (!SDL_IsGamepad(id))
		return false;

	SDL_Gamepad *gamepad = SDL_OpenGamepad(id);
	if (gamepad == NULL)
		return false;

	int count = 0;
	SDL_GamepadBinding **bindings = SDL_GetGamepadBindings(gamepad, &count);

	for (uint a = 0; a < n; ++a)
	{
		buttons[a] = -1;
		for (int i = 0; i < count; ++i)
		{
			const SDL_GamepadBinding *binding = bindings[i];
			if (binding->output_type == SDL_GAMEPAD_BINDTYPE_BUTTON && binding->output.button == wanted[a] &&
			    binding->input_type == SDL_GAMEPAD_BINDTYPE_BUTTON)
			{
				buttons[a] = binding->input.button;
				break;
			}
		}
	}

	SDL_free(bindings);
	SDL_CloseGamepad(gamepad);
	return true;
}

static void find_switch_buttons(int j)
{
	// LB, RB and Y
	static const SDL_GamepadButton switches[3] =
	{
		SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_NORTH,
	};
	if (!mapped_buttons(j, switches, COUNTOF(switches), joystick[j].switch_button))
		for (uint b = 0; b < COUNTOF(joystick[j].switch_button); ++b)
			joystick[j].switch_button[b] = -1;
}

// Assigns the seven actions their gamepad defaults: the buttons SDL maps to default_gamepad_buttons, and the triggers
// to the sidekicks; without mapped triggers, shoulder_gamepad_buttons and no super-bomb action, so the sidekicks drop
// bombs. Changes nothing and returns false unless all the buttons map to plain buttons.
static bool assign_gamepad_actions(int j)
{
	const bool triggers = joystick[j].gamepad && SDL_GamepadHasAxis(joystick[j].gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) &&
	                      SDL_GamepadHasAxis(joystick[j].gamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
	const SDL_GamepadButton *wanted = triggers ? default_gamepad_buttons : shoulder_gamepad_buttons;
	const uint count = triggers ? COUNTOF(default_gamepad_buttons) : COUNTOF(shoulder_gamepad_buttons);
	int buttons[6];
	if (!mapped_buttons(j, wanted, count, buttons))
		return false;
	for (uint a = 0; a < count; ++a)
		if (buttons[a] < 0)
			return false;

	for (uint a = 0; a < JOY_ACTIONS; ++a)
		memset(joystick[j].assignment[JOY_ASSIGNMENT(a)], 0, sizeof(joystick[j].assignment[0]));  // type NONE
	for (uint a = 0; a < count; ++a)
		joystick[j].assignment[JOY_ASSIGNMENT(triggers ? default_gamepad_actions[a] : a)][0] = (Joystick_assignment){ .type = BUTTON, .num = buttons[a] };
	if (triggers)
	{
		joystick[j].assignment[JOY_ASSIGNMENT(JOY_LEFT_SIDEKICK)][0] = (Joystick_assignment){ .type = TRIGGER, .num = SDL_GAMEPAD_AXIS_LEFT_TRIGGER };
		joystick[j].assignment[JOY_ASSIGNMENT(JOY_RIGHT_SIDEKICK)][0] = (Joystick_assignment){ .type = TRIGGER, .num = SDL_GAMEPAD_AXIS_RIGHT_TRIGGER };
	}
	return true;
}

// Whether the first count actions hold exactly these assignments, one each
static bool has_actions(int j, const Joystick_assignment *expected, uint count)
{
	for (uint a = 0; a < count; ++a)
	{
		const Joystick_assignment *assignment = joystick[j].assignment[JOY_ASSIGNMENT(a)];
		if (!joystick_assignment_cmp(&assignment[0], &expected[a]) || assignment[1].type != NONE)
			return false;
	}
	return true;
}

// Whether the first six actions, fire to pause, hold exactly these buttons, one each
static bool has_action_buttons(int j, const int buttons[6])
{
	Joystick_assignment expected[6];
	for (int a = 0; a < 6; ++a)
		expected[a] = (Joystick_assignment){ .type = buttons[a] >= 0 ? BUTTON : NONE, .num = MAX(buttons[a], 0) };
	return has_actions(j, expected, 6);
}

// Whether the actions hold v1.2's gamepad defaults: A, B, the triggers, Back, Start and RB for the super bomb
static bool has_v12_gamepad_defaults(int j)
{
	static const SDL_GamepadButton wanted[5] =
	{
		SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_START,
		SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
	};
	int buttons[COUNTOF(wanted)];
	if (!mapped_buttons(j, wanted, COUNTOF(wanted), buttons))
		return false;
	for (uint a = 0; a < COUNTOF(buttons); ++a)
		if (buttons[a] < 0)
			return false;
	const Joystick_assignment expected[JOY_ACTIONS] =
	{
		[JOY_FIRE] = { .type = BUTTON, .num = buttons[0] },
		[JOY_CHANGE_FIRE] = { .type = BUTTON, .num = buttons[1] },
		[JOY_LEFT_SIDEKICK] = { .type = TRIGGER, .num = SDL_GAMEPAD_AXIS_LEFT_TRIGGER },
		[JOY_RIGHT_SIDEKICK] = { .type = TRIGGER, .num = SDL_GAMEPAD_AXIS_RIGHT_TRIGGER },
		[JOY_MENU] = { .type = BUTTON, .num = buttons[2] },
		[JOY_PAUSE] = { .type = BUTTON, .num = buttons[3] },
		[JOY_SUPERBOMB] = { .type = BUTTON, .num = buttons[4] },
	};
	return has_actions(j, expected, JOY_ACTIONS);
}

// Whether the actions hold the gamepad defaults of earlier versions, with LB and RB on the sidekicks
static bool has_old_gamepad_defaults(int j)
{
	int buttons[COUNTOF(shoulder_gamepad_buttons)];
	if (!mapped_buttons(j, shoulder_gamepad_buttons, COUNTOF(shoulder_gamepad_buttons), buttons))
		return false;
	for (uint a = 0; a < COUNTOF(buttons); ++a)
		if (buttons[a] < 0)
			return false;
	return has_action_buttons(j, buttons);
}

// A new super-bomb action takes X unless another action already uses it.
static void assign_default_superbomb(int j)
{
	static const SDL_GamepadButton superbomb = SDL_GAMEPAD_BUTTON_WEST;
	int x;
	if (!mapped_buttons(j, &superbomb, 1, &x) || x < 0)
		return;
	const Joystick_assignment input = { .type = BUTTON, .num = x };
	for (uint a = 0; a < JOY_ASSIGNMENT(JOY_SUPERBOMB); ++a)
		for (uint i = 0; i < COUNTOF(joystick[j].assignment[a]); ++i)
			if (joystick_assignment_cmp(&input, &joystick[j].assignment[a][i]))
				return;
	joystick[j].assignment[JOY_ASSIGNMENT(JOY_SUPERBOMB)][0] = input;
}

// Whether the actions hold the raw default of earlier versions, buttons 1-6 in order, which puts pause on a gamepad's Guide button
static bool has_raw_action_defaults(int j)
{
	const int count = SDL_GetNumJoystickButtons(joystick[j].handle);
	int buttons[6];
	for (int a = 0; a < 6; ++a)
		buttons[a] = a < count ? a : -1;
	return has_action_buttons(j, buttons);
}
#else
static void find_switch_buttons(int j)
{
	for (uint b = 0; b < COUNTOF(joystick[j].switch_button); ++b)
		joystick[j].switch_button[b] = -1;
}
#endif

void reset_joystick_assignments(int j)
{
	assert(j < joysticks);
	
	// defaults: first 2 axes, first hat, first 6 buttons
	for (uint a = 0; a < COUNTOF(joystick[j].assignment); a++)
	{
		// clear assignments
		for (uint i = 0; i < COUNTOF(joystick[j].assignment[a]); i++)
			joystick[j].assignment[a][i].type = NONE;
		
		if (a < JOY_DIRECTIONS)
		{
#ifdef WITH_SDL3
            if (SDL_GetNumJoystickAxes(joystick[j].handle) >= 2)
#else
			if (SDL_JoystickNumAxes(joystick[j].handle) >= 2)
#endif
			{
				joystick[j].assignment[a][0].type = AXIS;
				joystick[j].assignment[a][0].num = (a + 1) % 2;
				joystick[j].assignment[a][0].negative_axis = (a == 0 || a == 3);
			}

#ifdef WITH_SDL3
            if (SDL_GetNumJoystickHats(joystick[j].handle) >= 1)
#else
			if (SDL_JoystickNumHats(joystick[j].handle) >= 1)
#endif
			{
				joystick[j].assignment[a][1].type = HAT;
				joystick[j].assignment[a][1].num = 0;
				joystick[j].assignment[a][1].x_axis = (a == 1 || a == 3);
				joystick[j].assignment[a][1].negative_axis = (a == 0 || a == 3);
			}
#if defined(__PS2__)
            static const char remap[4] = { 4, 5, 6, 7 }; // maps to correct button (UP, RIGHT, DOWN, LEFT)

            joystick[j].assignment[a][1].type = BUTTON;
            joystick[j].assignment[a][1].num = remap[a];
#elif defined(VITA) || defined(PSP)
            static const char remap[4] = { 8, 9, 6, 7 }; // maps to correct button (UP, RIGHT, DOWN, LEFT)

            joystick[j].assignment[a][1].type = BUTTON;
            joystick[j].assignment[a][1].num = remap[a];
#endif
		}
#if !defined(VITA) && !defined(PSP) && !defined(__PS2__)
		else if (a < JOY_ASSIGNMENT(JOY_SUPERBOMB))  // no raw default for the super bomb: the sidekick buttons drop bombs
		{
#ifdef WITH_SDL3
            if (a - JOY_DIRECTIONS < (unsigned)SDL_GetNumJoystickButtons(joystick[j].handle))
#else
			if (a - JOY_DIRECTIONS < (unsigned)SDL_JoystickNumButtons(joystick[j].handle))
#endif
			{
				joystick[j].assignment[a][0].type = BUTTON;
				joystick[j].assignment[a][0].num = a - JOY_DIRECTIONS;
			}
		}
#endif
	}

#if defined(__PS2__)
    joystick[j].assignment[JOY_ASSIGNMENT(JOY_FIRE)][0].type = BUTTON;
    joystick[j].assignment[JOY_ASSIGNMENT(JOY_FIRE)][0].num = 14; // X (fire)

    joystick[j].assignment[JOY_ASSIGNMENT(JOY_CHANGE_FIRE)][0].type = BUTTON;
    joystick[j].assignment[JOY_ASSIGNMENT(JOY_CHANGE_FIRE)][0].num = 13; // O (change fire)

    joystick[j].assignment[JOY_ASSIGNMENT(JOY_LEFT_SIDEKICK)][0].type = BUTTON;
    joystick[j].assignment[JOY_ASSIGNMENT(JOY_LEFT_SIDEKICK)][0].num = 10; // L (left sidekick)

    joystick[j].assignment[JOY_ASSIGNMENT(JOY_RIGHT_SIDEKICK)][0].type = BUTTON;
    joystick[j].assignment[JOY_ASSIGNMENT(JOY_RIGHT_SIDEKICK)][0].num = 11; // R (right sidekick)

    joystick[j].assignment[JOY_ASSIGNMENT(JOY_MENU)][0].type = BUTTON;
    joystick[j].assignment[JOY_ASSIGNMENT(JOY_MENU)][0].num = 0; // SELECT (menu)

    joystick[j].assignment[JOY_ASSIGNMENT(JOY_PAUSE)][0].type = BUTTON;
    joystick[j].assignment[JOY_ASSIGNMENT(JOY_PAUSE)][0].num = 3; // START (pause)
#elif defined(VITA) || defined(PSP)
    joystick[j].assignment[JOY_ASSIGNMENT(JOY_FIRE)][0].type = BUTTON;
    joystick[j].assignment[JOY_ASSIGNMENT(JOY_FIRE)][0].num = 2; // X (fire)

    joystick[j].assignment[JOY_ASSIGNMENT(JOY_CHANGE_FIRE)][0].type = BUTTON;
    joystick[j].assignment[JOY_ASSIGNMENT(JOY_CHANGE_FIRE)][0].num = 1; // O (change fire)

    joystick[j].assignment[JOY_ASSIGNMENT(JOY_LEFT_SIDEKICK)][0].type = BUTTON;
    joystick[j].assignment[JOY_ASSIGNMENT(JOY_LEFT_SIDEKICK)][0].num = 4; // L (left sidekick)

    joystick[j].assignment[JOY_ASSIGNMENT(JOY_RIGHT_SIDEKICK)][0].type = BUTTON;
    joystick[j].assignment[JOY_ASSIGNMENT(JOY_RIGHT_SIDEKICK)][0].num = 5; // R (right sidekick)

    joystick[j].assignment[JOY_ASSIGNMENT(JOY_MENU)][0].type = BUTTON;
    joystick[j].assignment[JOY_ASSIGNMENT(JOY_MENU)][0].num = 10; // SELECT (menu)

    joystick[j].assignment[JOY_ASSIGNMENT(JOY_PAUSE)][0].type = BUTTON;
    joystick[j].assignment[JOY_ASSIGNMENT(JOY_PAUSE)][0].num = 11; // START (pause)
#elif defined(__3DS__)
    joystick[j].assignment[JOY_ASSIGNMENT(JOY_FIRE)][0].type = BUTTON;
    joystick[j].assignment[JOY_ASSIGNMENT(JOY_FIRE)][0].num = 0; // A (fire)

    joystick[j].assignment[JOY_ASSIGNMENT(JOY_CHANGE_FIRE)][0].type = BUTTON;
    joystick[j].assignment[JOY_ASSIGNMENT(JOY_CHANGE_FIRE)][0].num = 1; // B (change fire)

    joystick[j].assignment[JOY_ASSIGNMENT(JOY_LEFT_SIDEKICK)][0].type = BUTTON;
    joystick[j].assignment[JOY_ASSIGNMENT(JOY_LEFT_SIDEKICK)][0].num = 10; // X (left sidekick)

    joystick[j].assignment[JOY_ASSIGNMENT(JOY_RIGHT_SIDEKICK)][0].type = BUTTON;
    joystick[j].assignment[JOY_ASSIGNMENT(JOY_RIGHT_SIDEKICK)][0].num = 11; // Y (right sidekick)

    joystick[j].assignment[JOY_ASSIGNMENT(JOY_MENU)][0].type = BUTTON;
    joystick[j].assignment[JOY_ASSIGNMENT(JOY_MENU)][0].num = 2; // back (menu)

    joystick[j].assignment[JOY_ASSIGNMENT(JOY_PAUSE)][0].type = BUTTON;
    joystick[j].assignment[JOY_ASSIGNMENT(JOY_PAUSE)][0].num = 3; // START (pause)
#elif defined(GAMEPAD_MAPPED_DEFAULTS)
	// A, B, the triggers, Back, Start and X; Android TV takes the Guide button for itself
	if (!assign_gamepad_actions(j))
		assign_default_superbomb(j);
#endif

	joystick[j].analog = false;
	joystick[j].sensitivity = 5;
	joystick[j].threshold = 5;
	joystick[j].sidekick_superbomb = superbomb_unassigned(j);
}

// The assignments' layout in opentyrian.cfg: 1 (no number) the defaults of earlier versions, 2 v1.2's triggers on the
// sidekicks and super bomb on RB, 3 the super bomb on X with LB and RB free for the gun switches.
enum { JOYSTICK_LAYOUT = 3 };

static const char* const assignment_names[] =
{
	"up",
	"right",
	"down",
	"left",
	"fire",
	"change fire",
	"left sidekick",
	"right sidekick",
	"menu",
	"pause",
	"super bomb",
};

bool load_joystick_assignments(Config *config, int j)
{
#ifdef WITH_SDL3
	ConfigSection *section = config_find_section(config, "joystick", SDL_GetJoystickName(joystick[j].handle));
#else
#ifdef WITH_SDL1
    ConfigSection *section = config_find_section(config, "joystick", SDL_JoystickName(j));
#else
    ConfigSection *section = config_find_section(config, "joystick", SDL_JoystickName(joystick[j].handle));
#endif
#endif

	if (section == NULL)
		return false;
	
	if (!config_get_bool_option(section, "analog", &joystick[j].analog))
		joystick[j].analog = false;
	
	joystick[j].sensitivity = config_get_or_set_int_option(section, "sensitivity", 5);

	joystick[j].threshold = config_get_or_set_int_option(section, "threshold", 5);
	
	bool superbomb_saved = false;
	for (size_t a = 0; a < COUNTOF(assignment_names); ++a)
	{
		for (unsigned int i = 0; i < COUNTOF(joystick[j].assignment[a]); ++i)
			joystick[j].assignment[a][i].type = NONE;
		
		ConfigOption *option = config_get_option(section, assignment_names[a]);
		if (option == NULL)
			continue;
		superbomb_saved |= a == JOY_ASSIGNMENT(JOY_SUPERBOMB);
		
		foreach_option_i_value(i, value, option)
		{
			if (i >= COUNTOF(joystick[j].assignment[a]))
				break;
			
			code_to_assignment(&joystick[j].assignment[a][i], value);
		}
	}

	int layout;
	if (!config_get_int_option(section, "layout", &layout))
		layout = 1;
#ifdef GAMEPAD_MAPPED_DEFAULTS
	// Actions saved with an earlier default move to today's gamepad defaults once: before the layout number, buttons 1-6
	// or A, B, LB, RB, Back and Start; at layout 2, v1.2's. Directions and other settings stay, as do custom actions,
	// and a super-bomb action not saved before the layout number takes X. From then on the saved layout is the
	// player's, whatever it holds.
	if (layout < 2 &&
	    !((has_raw_action_defaults(j) || has_old_gamepad_defaults(j)) && assign_gamepad_actions(j)) && !superbomb_saved)
		assign_default_superbomb(j);
	else if (layout == 2 && has_v12_gamepad_defaults(j))
		assign_gamepad_actions(j);
#else
	(void)superbomb_saved;
#endif
	// Without the item: assignments from before the layout number never had a super-bomb action, and later ones
	// take the pad's defaults' (the caller resets to them first).
	bool sidekick_bombs;
	if (!config_get_bool_option(section, "sidekick bombs", &sidekick_bombs))
		sidekick_bombs = layout < 2 || joystick[j].sidekick_superbomb;
	joystick[j].sidekick_superbomb = sidekick_bombs && superbomb_unassigned(j);

	return true;
}

bool save_joystick_assignments(Config *config, int j)
{
#ifdef WITH_SDL3
    ConfigSection *section = config_find_or_add_section(config, "joystick", SDL_GetJoystickName(joystick[j].handle));
#else
#ifdef WITH_SDL1
    ConfigSection *section = config_find_or_add_section(config, "joystick", SDL_JoystickName(j));
#else
	ConfigSection *section = config_find_or_add_section(config, "joystick", SDL_JoystickName(joystick[j].handle));
#endif
#endif
    
	if (section == NULL)
		exit(EXIT_FAILURE);  // out of memory
	
	config_set_bool_option(section, "analog", joystick[j].analog, NO_YES);
	
	config_set_int_option(section, "sensitivity", joystick[j].sensitivity);
	
	config_set_int_option(section, "threshold", joystick[j].threshold);

	config_set_int_option(section, "layout", JOYSTICK_LAYOUT);

	config_set_bool_option(section, "sidekick bombs", joystick[j].sidekick_superbomb, NO_YES);
	
	for (size_t a = 0; a < COUNTOF(assignment_names); ++a)
	{
		ConfigOption *option = config_set_option(section, assignment_names[a], NULL);
		if (option == NULL)
			exit(EXIT_FAILURE);  // out of memory
		
		option = config_set_value(option, NULL);
		if (option == NULL)
			exit(EXIT_FAILURE);  // out of memory

		for (size_t i = 0; i < COUNTOF(joystick[j].assignment[a]); ++i)
		{
			if (joystick[j].assignment[a][i].type == NONE)
				continue;
			
			option = config_add_value(option, assignment_to_code(&joystick[j].assignment[a][i]));
			if (option == NULL)
				exit(EXIT_FAILURE);  // out of memory
		}
	}
	
	return true;
}

// fills buffer with comma separated list of assigned joystick functions
void joystick_assignments_to_string(char *buffer, size_t buffer_len, const Joystick_assignment *assignments)
{
	strlcpy(buffer, "", buffer_len);
	
	bool comma = false;
	for (uint i = 0; i < COUNTOF(*joystick->assignment); ++i)
	{
		if (assignments[i].type == NONE)
			continue;
		
		size_t len = snprintf(buffer, buffer_len, "%s%s",
		                      comma ? ", " : "",
		                      assignment_to_code(&assignments[i]));
		buffer += len;
		buffer_len -= len;
		
		comma = true;
	}
}

// reverse of assignment_to_code()
void code_to_assignment(Joystick_assignment *assignment, const char *buffer)
{
	memset(assignment, 0, sizeof(*assignment));

	const char *code = buffer;
	while (isspace((unsigned char)*code))
		++code;
	if (!strcmp(code, "LT") || !strcmp(code, "RT"))
	{
		assignment->type = TRIGGER;
		assignment->num = code[0] == 'L' ? SDL_GAMEPAD_AXIS_LEFT_TRIGGER : SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
		return;
	}

	char axis = 0, direction = 0;
	
	if (sscanf(buffer, " AX %d%c", &assignment->num, &direction) == 2)
		assignment->type = AXIS;
	else if (sscanf(buffer, " BTN %d", &assignment->num) == 1)
		assignment->type = BUTTON;
	else if (sscanf(buffer, " H %d%c%c", &assignment->num, &axis, &direction) == 3)
		assignment->type = HAT;
	
	if (assignment->num == 0)
		assignment->type = NONE;
	else
		--assignment->num;
	
#ifdef WITH_SDL
    assignment->x_axis = (_toupper(axis) == 'X');
    assignment->negative_axis = (_toupper(direction) == '-');
#else
	assignment->x_axis = (toupper(axis) == 'X');
	assignment->negative_axis = (toupper(direction) == '-');
#endif
}

/* gives the short (6 or less characters) identifier for a joystick assignment
 * 
 * two of these per direction/action is all that can fit on the joystick config screen,
 * assuming two digits for the axis/button/hat number
 */
const char * assignment_to_code(const Joystick_assignment *assignment)
{
	static char name[16];
	
	switch (assignment->type)
	{
	case NONE:
		strlcpy(name, "", sizeof(name));
		break;
		
	case AXIS:
		snprintf(name, sizeof(name), "AX %d%c",
		         (int)(assignment->num + 1),
		         assignment->negative_axis ? '-' : '+');
		break;
		
	case BUTTON:
		snprintf(name, sizeof(name), "BTN %d",
		         assignment->num + 1);
		break;
		
	case HAT:
		snprintf(name, sizeof(name), "H %d%c%c",
		         (int)(assignment->num + 1),
		         assignment->x_axis ? 'X' : 'Y',
		         assignment->negative_axis ? '-' : '+');
		break;

	case TRIGGER:
		strlcpy(name, assignment->num == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? "LT" : "RT", sizeof(name));
		break;
	}
	
	return name;
}

// captures joystick input for configuring assignments
// returns false if non-joystick input was detected
// TODO: input from joystick other than the one being configured probably should not be ignored
bool detect_joystick_assignment(int j, Joystick_assignment *assignment)
{
	// get initial joystick state to compare against to see if anything was pressed

#ifdef WITH_SDL3
    const int axes = SDL_GetNumJoystickAxes(joystick[j].handle);
#else
	const int axes = SDL_JoystickNumAxes(joystick[j].handle);
#endif

	Sint16 *axis = malloc(axes * sizeof(*axis));
	for (int i = 0; i < axes; i++)
#ifdef WITH_SDL3
        axis[i] = SDL_GetJoystickAxis(joystick[j].handle, i);
#else
		axis[i] = SDL_JoystickGetAxis(joystick[j].handle, i);
#endif
	
#ifdef WITH_SDL3
    const int buttons = SDL_GetNumJoystickButtons(joystick[j].handle);
#else
	const int buttons = SDL_JoystickNumButtons(joystick[j].handle);
#endif

	Uint8 *button = malloc(buttons * sizeof(*button));
	for (int i = 0; i < buttons; i++)
#ifdef WITH_SDL3
        button[i] = SDL_GetJoystickButton(joystick[j].handle, i);

    const int hats = SDL_GetNumJoystickHats(joystick[j].handle);
#else
		button[i] = SDL_JoystickGetButton(joystick[j].handle, i);

    const int hats = SDL_JoystickNumHats(joystick[j].handle);
#endif

	Uint8 *hat = malloc(hats * sizeof(*hat));
	for (int i = 0; i < hats; i++)
#ifdef WITH_SDL3
        hat[i] = SDL_GetJoystickHat(joystick[j].handle, i);
#else
		hat[i] = SDL_JoystickGetHat(joystick[j].handle, i);
#endif

	
	bool detected = false;
	
	do
	{
		setDelay(1);

#ifdef WITH_SDL3
        SDL_UpdateJoysticks();
#else
		SDL_JoystickUpdate();
#endif

		for (int i = 0; i < axes; ++i)
		{
#ifdef WITH_SDL3
            Sint16 temp = SDL_GetJoystickAxis(joystick[j].handle, i);
#else
			Sint16 temp = SDL_JoystickGetAxis(joystick[j].handle, i);
#endif

			if (abs(temp - axis[i]) > joystick_analog_max * 2 / 3)
			{
				assignment->type = AXIS;
				assignment->num = i;
				assignment->negative_axis = temp < axis[i];
				detected = true;
				break;
			}
		}
		
		for (int i = 0; i < buttons; ++i)
		{
#ifdef WITH_SDL3
            Uint8 new_button = SDL_GetJoystickButton(joystick[j].handle, i),
#else
			Uint8 new_button = SDL_JoystickGetButton(joystick[j].handle, i),
#endif
			      changed = button[i] ^ new_button;
			
			if (!changed)
				continue;
			
			if (new_button == 0) // button was released
			{
				button[i] = new_button;
			}
			else                 // button was pressed
			{
				assignment->type = BUTTON;
				assignment->num = i;
				detected = true;
				break;
			}
		}
		
		for (int i = 0; i < hats; ++i)
		{
#ifdef WITH_SDL3
            Uint8 new_hat = SDL_GetJoystickHat(joystick[j].handle, i),
#else
			Uint8 new_hat = SDL_JoystickGetHat(joystick[j].handle, i),
#endif
			      changed = hat[i] ^ new_hat;
			
			if (!changed)
				continue;
			
			if ((new_hat & changed) == SDL_HAT_CENTERED) // hat was centered
			{
				hat[i] = new_hat;
			}
			else
			{
				assignment->type = HAT;
				assignment->num = i;
				assignment->x_axis = changed & (SDL_HAT_LEFT | SDL_HAT_RIGHT);
				assignment->negative_axis = changed & (SDL_HAT_LEFT | SDL_HAT_UP);
				detected = true;
			}
		}
		
		service_SDL_events(true);
		JE_showVGA();
		
		wait_delay();
	} while (!detected && !newkey && !newmouse);
	
	free(axis);
	free(button);
	free(hat);
	
	return detected;
}

// compares relevant parts of joystick assignments for equality
bool joystick_assignment_cmp(const Joystick_assignment *a, const Joystick_assignment *b)
{
	if (a->type == b->type)
	{
		switch (a->type)
		{
		case NONE:
			return true;
		case AXIS:
			return (a->num == b->num) &&
			       (a->negative_axis == b->negative_axis);
		case BUTTON:
		case TRIGGER:
			return (a->num == b->num);
		case HAT:
			return (a->num == b->num) &&
			       (a->x_axis == b->x_axis) &&
			       (a->negative_axis == b->negative_axis);
		}
	}
	
	return false;
}
