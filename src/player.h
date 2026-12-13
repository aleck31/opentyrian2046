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
#ifndef PLAYER_H
#define PLAYER_H

#include "config.h"
#include "opentyr.h"
#include "sprite.h"

enum
{
	FRONT_WEAPON = 0,
	REAR_WEAPON = 1
};

enum
{
	LEFT_SIDEKICK = 0,
	RIGHT_SIDEKICK = 1
};

typedef struct
{
	Uint8 ship;
	Uint8 generator;
	Uint8 shield;
	struct
	{
		Uint8 id;
		Uint8 power;
	} weapon[2];
	Uint8 sidekick[2];
	Uint8 special;
	
	// Dragonwing only:
	// repeatedly collecting the same powerup gives a series of sidekick upgrades
	Uint8 sidekick_series;
	Uint8 sidekick_level;
	
	// Single-player only
	Uint8 super_arcade_mode;  // stored as an item for compatibility :(
}
PlayerItems;

typedef struct
{
	ulong cash;
	
	PlayerItems items, last_items;
	
	bool is_dragonwing;  // i.e., is player 2
	Uint8 *lives;        // the current life included: arcade_lives under arcade_lives_rules(), else the main gun's power
	Uint8 arcade_lives;
	Uint8 lost_level_weapon;  // the main gun's weapon when a death took a level, dropped as its capsule at the respawn; else 0
	
	// calculatable
	uint shield_max;
	uint initial_armor;
	uint shot_hit_area_x, shot_hit_area_y;
	
	// state
	bool is_alive;
	uint invulnerable_ticks;  // ticks until ship can be damaged
	uint exploding_ticks;     // ticks until ship done exploding
	uint shield;
	uint armor;
	uint weapon_mode;
	uint superbombs;
	uint purple_balls_needed;
	uint rear_balls_needed;   // one player under the arcade rules: purple-ball worth the rear gun needs for its next level
	
	int x, y;
	int old_x[20], old_y[20];

	// The ship as JE_playerMovement last drew it, which pickups must touch: its sheet, graphic and banking frame
	const Sprite2_array *ship_sheet;
	int ship_graphic, ship_frame;
	
	int x_velocity, y_velocity;
	uint x_friction_ticks, y_friction_ticks;  // ticks until friction is applied
	
	int delta_x_shot_move, delta_y_shot_move;
	
	int last_x_shot_move, last_y_shot_move;
	int last_x_explosion_follow, last_y_explosion_follow;
	
	struct
	{
		// calculatable
		int ammo_max;
		uint ammo_refill_ticks_max;
		uint style;  // affects movement and size
		
		// state
		int x, y;
		int ammo;
		uint ammo_refill_ticks;
		
		bool animation_enabled;
		uint animation_frame;
		
		uint charge;
		uint charge_ticks;
	}
	sidekick[2];
}
Player;

extern Player player[2];

static inline bool all_players_dead(void)
{
	return (!player[0].is_alive && (!twoPlayerMode || !player[1].is_alive));
}

static inline bool all_players_alive(void)
{
	return (player[0].is_alive && (!twoPlayerMode || player[1].is_alive));
}

void calc_purple_balls_needed(Player *);
// A level start or respawn restarts the rear gun's capsule progress, as it does the purple balls'.
void reset_rear_balls(Player *);
bool power_up_weapon(Player *, uint port);
void handle_got_purple_ball(Player *);

// Each gun's last three weapons, most recent first, 0 when empty: the front gun, then the rear gun, which is player 2's
// in two-player games. A new game clears them; saves keep them.
extern Uint8 gun_weapons[2][3];

// 1 Player Arcade, 2 Player Arcade and Super Tyrian outside recordings: guns remember their weapons, LB and RB switch
// them, and a capsule for the current weapon powers it up.
bool arcade_weapon_rules(void);
// A weapon capsule for this player's gun on a port; a death drop gives the gun back the level it lost.
void take_weapon_capsule(Player *, uint port, Uint8 weapon, bool death_drop);

enum { ARCADE_LIVES_START = 3, ARCADE_LIVES_MAX = 9 };

// The arcade weapon rules outside network games: lives are their own count, power capsules give lives, and a death
// costs a level of the main gun, which drops as a capsule to collect again.
bool arcade_lives_rules(void);
// Each level start: points each player's lives at the count the current game uses and forgets levels not dropped.
void bind_player_lives(void);
// A ship that just blew up: under arcade_lives_rules(), unless it was its last life, its main gun loses a level. A gun at
// level 1, or whose weapon has no capsule, loses none.
void lose_level_on_death(Player *);
// A respawn after a death that took a level drops it above the ship as a capsule of the gun's weapon.
void drop_lost_level(Player *);
// A level ending before such a respawn gives the level back, since no capsule could offer it.
void return_undropped_levels(void);
// The next older remembered weapon, with the gun's power; false when the gun remembers no other.
bool switch_gun_weapon(uint port);
// The special weapon a front weapon's capsule gives in the arcade modes.
void set_arcade_special(Uint8 front_weapon);

// The sidekick owner's last three sidekicks, most recent first: player 1's pair, or player 2's series at its level in
// two-player games. A new game clears them; saves keep the sidekicks and levels, and each level starts them full.
typedef struct
{
	Uint8 sidekick[2];    // left and right
	Uint8 series, level;  // two-player games: the series and its level, 101 to 103; 0 when the entry is empty
	bool kept;            // state holds the ammo and charge the sidekicks were left with; else they start full
	struct { int ammo; uint ammo_refill_ticks, charge, charge_ticks; } state[2];
}
RememberedSidekicks;
extern RememberedSidekicks sidekick_memory[3];

// The arcade weapon rules outside network games: the sidekicks are remembered, and Y switches them in one-player games
// and player 2's RB in two-player games.
bool arcade_sidekick_rules(void);
// A sidekick capsule of this type for the sidekick owner: both of player 1's sides, or player 2's series, which goes up
// a level when it is the current one.
void take_sidekick_capsule(Uint8 type);
// The next older remembered sidekicks, as they were left; false when the memory holds no others.
bool switch_sidekicks(void);
// A level start fills every remembered sidekick again, as it does the current ones.
void refill_remembered_sidekicks(void);

// The player a pointer steers in two-player games.
extern JE_byte mousePlayerNumber;

#endif // PLAYER_H
