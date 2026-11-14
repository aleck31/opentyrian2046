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
