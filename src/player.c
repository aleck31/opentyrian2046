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
#include "player.h"

#include "mainint.h"
#include "network.h"
#include "save.h"
#include "varz.h"

#include <string.h>

Player player[2];

void calc_purple_balls_needed(Player *this_player)
{
	static const uint purple_balls_required[12] = { 1, 1, 2, 4, 8, 12, 16, 20, 25, 30, 40, 50 };
	
	this_player->purple_balls_needed = purple_balls_required[*this_player->lives];
}

bool power_up_weapon(Player *this_player, uint port)
{
	const bool can_power_up = this_player->items.weapon[port].id != 0 &&  // not None
	                          this_player->items.weapon[port].power < 11; // not at max power
	if (can_power_up)
	{
		++this_player->items.weapon[port].power;
		shotMultiPos[port] = 0; // TODO: should be part of Player structure
		
		calc_purple_balls_needed(this_player);
	}
	else  // cash consolation prize
	{
		this_player->cash += 1000;
	}
	
	return can_power_up;
}

void handle_got_purple_ball(Player *this_player)
{
	if (this_player->purple_balls_needed > 1)
		--this_player->purple_balls_needed;
	else
		power_up_weapon(this_player, this_player->is_dragonwing ? REAR_WEAPON : FRONT_WEAPON);
}

Uint8 gun_weapons[2][3];

bool arcade_weapon_rules(void)
{
	return (game_mode == GAME_ARCADE || game_mode == GAME_TWO_PLAYER || game_mode == GAME_SUPER_TYRIAN) && !galagaMode &&
	       !original_gameplay();
}

// Puts a weapon first in a gun's memory; when the memory is full, the oldest weapon drops out.
static void remember_weapon(uint port, Uint8 weapon)
{
	if (weapon == 0)
		return;
	Uint8 *const weapons = gun_weapons[port];
	unsigned int i = 0;
	while (i < COUNTOF(gun_weapons[port]) - 1 && weapons[i] != weapon)
		++i;
	memmove(weapons + 1, weapons, i);
	weapons[0] = weapon;
}

void take_weapon_capsule(Player *this_player, uint port, Uint8 weapon)
{
	if (arcade_weapon_rules())
	{
		if (this_player->items.weapon[port].id == weapon)
			power_up_weapon(this_player, port);
		// The weapon it replaces stays remembered, ahead of older ones.
		remember_weapon(port, this_player->items.weapon[port].id);
		remember_weapon(port, weapon);
	}
	this_player->items.weapon[port].id = weapon;
}

bool switch_gun_weapon(uint port)
{
	Player *const owner = port == REAR_WEAPON && twoPlayerMode ? &player[1] : &player[0];
	const Uint8 current = owner->items.weapon[port].id;
	if (current == 0)
		return false;
	const Uint8 *const weapons = gun_weapons[port];
	if (memchr(weapons, current, COUNTOF(gun_weapons[port])) == NULL)
		remember_weapon(port, current);

	unsigned int count = 0, at = 0;
	for (; count < COUNTOF(gun_weapons[port]) && weapons[count] != 0; ++count)
		if (weapons[count] == current)
			at = count;
	if (count < 2)
		return false;

	// Presses go round the memory without reordering it.
	owner->items.weapon[port].id = weapons[(at + 1) % count];
	shotMultiPos[port] = 0;
	if (port == FRONT_WEAPON)
		set_arcade_special(owner->items.weapon[port].id);
	return true;
}

RememberedSidekicks sidekick_memory[3];

bool arcade_sidekick_rules(void)
{
	return arcade_weapon_rules() && !isNetworkGame;
}

static Player *sidekick_owner(void)
{
	return &player[twoPlayerMode ? 1 : 0];
}

// The owner's sidekicks now, as an entry without state
static RememberedSidekicks current_sidekicks(void)
{
	const Player *const owner = sidekick_owner();
	RememberedSidekicks entry = { .sidekick = { owner->items.sidekick[LEFT_SIDEKICK], owner->items.sidekick[RIGHT_SIDEKICK] } };
	if (twoPlayerMode)
	{
		entry.series = owner->items.sidekick_series;
		entry.level = owner->items.sidekick_level;
	}
	return entry;
}

static bool no_sidekicks(const RememberedSidekicks *entry)
{
	return twoPlayerMode ? entry->series == 0 : entry->sidekick[0] == 0 && entry->sidekick[1] == 0;
}

// A two-player entry is its series at any level, player 1's its pair.
static bool same_sidekicks(const RememberedSidekicks *a, const RememberedSidekicks *b)
{
	return twoPlayerMode ? a->series == b->series : a->sidekick[0] == b->sidekick[0] && a->sidekick[1] == b->sidekick[1];
}

static int remembered_sidekicks(const RememberedSidekicks *entry)
{
	for (unsigned int i = 0; i < COUNTOF(sidekick_memory) && !no_sidekicks(&sidekick_memory[i]); ++i)
		if (same_sidekicks(&sidekick_memory[i], entry))
			return i;
	return -1;
}

// Puts sidekicks first in the memory in place of their earlier entry; when the memory is full, the oldest drops out.
static void remember_sidekicks(const RememberedSidekicks *entry)
{
	if (no_sidekicks(entry))
		return;
	unsigned int i = 0;
	while (i < COUNTOF(sidekick_memory) - 1 && !same_sidekicks(&sidekick_memory[i], entry))
		++i;
	memmove(sidekick_memory + 1, sidekick_memory, i * sizeof(*sidekick_memory));
	sidekick_memory[0] = *entry;
}

// Records the owner's sidekicks' ammo and charge in their entry.
static void keep_sidekick_state(RememberedSidekicks *entry)
{
	const Player *const owner = sidekick_owner();
	entry->kept = true;
	for (unsigned int i = 0; i < COUNTOF(entry->state); ++i)
	{
		entry->state[i].ammo = owner->sidekick[i].ammo;
		entry->state[i].ammo_refill_ticks = owner->sidekick[i].ammo_refill_ticks;
		entry->state[i].charge = owner->sidekick[i].charge;
		entry->state[i].charge_ticks = owner->sidekick[i].charge_ticks;
	}
}

// The sidekicks a capsule replaces stay remembered, ahead of older ones, as they were left.
static void leave_sidekicks(void)
{
	RememberedSidekicks entry = current_sidekicks();
	keep_sidekick_state(&entry);
	remember_sidekicks(&entry);
}

void take_sidekick_capsule(Uint8 type)
{
	Player *const owner = sidekick_owner();
	const bool memory = arcade_sidekick_rules();
	if (twoPlayerMode)
	{
		// A different series than the current one starts at its least powerful level, or the level it was remembered at;
		// the current one powers up.
		if (type != owner->items.sidekick_series)
		{
			const int at = memory ? remembered_sidekicks(&(RememberedSidekicks){ .series = type }) : -1;
			const Uint8 level = at >= 0 ? sidekick_memory[at].level : 101;
			if (memory)
				leave_sidekicks();
			owner->items.sidekick_series = type;
			owner->items.sidekick_level = level;
		}
		else if (owner->items.sidekick_level < 103)
		{
			++owner->items.sidekick_level;
		}

		const uint level = owner->items.sidekick_level - 100 - 1;
		for (uint i = 0; i < COUNTOF(owner->items.sidekick); ++i)
			owner->items.sidekick[i] = optionSelect[owner->items.sidekick_series][level][i];
	}
	else
	{
		if (memory && (owner->items.sidekick[LEFT_SIDEKICK] != type || owner->items.sidekick[RIGHT_SIDEKICK] != type))
			leave_sidekicks();
		for (uint i = 0; i < COUNTOF(owner->items.sidekick); ++i)
			owner->items.sidekick[i] = type;
	}
	if (memory)
	{
		const RememberedSidekicks taken = current_sidekicks();
		remember_sidekicks(&taken);
	}
	shotMultiPos[SHOT_LEFT_SIDEKICK] = 0;
	shotMultiPos[SHOT_RIGHT_SIDEKICK] = 0;
	JE_initOptions();
}

bool switch_sidekicks(void)
{
	const RememberedSidekicks current = current_sidekicks();
	if (no_sidekicks(&current))
		return false;
	if (remembered_sidekicks(&current) < 0)
		remember_sidekicks(&current);

	unsigned int count = 0, at = 0;
	for (; count < COUNTOF(sidekick_memory) && !no_sidekicks(&sidekick_memory[count]); ++count)
		if (same_sidekicks(&sidekick_memory[count], &current))
			at = count;
	if (count < 2)
		return false;

	// Presses go round the memory without reordering it, and leave each entry's ammo and charge as they were.
	sidekick_memory[at] = current;
	keep_sidekick_state(&sidekick_memory[at]);
	const RememberedSidekicks *const next = &sidekick_memory[(at + 1) % count];
	Player *const owner = sidekick_owner();
	owner->items.sidekick[LEFT_SIDEKICK] = next->sidekick[0];
	owner->items.sidekick[RIGHT_SIDEKICK] = next->sidekick[1];
	if (twoPlayerMode)
	{
		owner->items.sidekick_series = next->series;
		owner->items.sidekick_level = next->level;
	}
	shotMultiPos[SHOT_LEFT_SIDEKICK] = 0;
	shotMultiPos[SHOT_RIGHT_SIDEKICK] = 0;
	JE_initOptions();
	if (next->kept)
		for (unsigned int i = 0; i < COUNTOF(next->state); ++i)
		{
			owner->sidekick[i].ammo = next->state[i].ammo;
			owner->sidekick[i].ammo_refill_ticks = next->state[i].ammo_refill_ticks;
			owner->sidekick[i].charge = next->state[i].charge;
			owner->sidekick[i].charge_ticks = next->state[i].charge_ticks;
		}
	return true;
}

void refill_remembered_sidekicks(void)
{
	for (unsigned int i = 0; i < COUNTOF(sidekick_memory); ++i)
		sidekick_memory[i].kept = false;
}

void set_arcade_special(Uint8 front_weapon)
{
	player[0].items.special = specialArcadeWeapon[front_weapon - 1];
	if (player[0].items.special > 0)
	{
		shotMultiPos[SHOT_SPECIAL] = 0;
		shotRepeat[SHOT_SPECIAL] = 0;
		shotMultiPos[SHOT_SPECIAL2] = 0;
		shotRepeat[SHOT_SPECIAL2] = 0;
	}
}
