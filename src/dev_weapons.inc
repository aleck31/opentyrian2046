// OPENTYRIAN_WEAPON_TEST=1 checks the arcade weapon rules outside any recording: capsules collected by the real
// JE_playerCollide, switching, the same-capsule power-up, the sidekick memory, the original rules of recordings, the
// saved memory, and the LB, RB, triggers and X of a virtual Xbox pad, two-player devices and the ships at level start;
// then the pickup reach around a real ship under both rules. It prints `weapon-test: pass CHECKS` or a FAIL line per check, then exits.
static unsigned int weapon_checks, weapon_failures;

static void weapon_expect(bool ok, const char *what)
{
	++weapon_checks;
	if (!ok)
	{
		++weapon_failures;
		printf("weapon-test: FAIL %s: front %u/%u rear %u/%u, p2 rear %u, memory %u %u %u / %u %u %u, special %u\n", what,
		       player[0].items.weapon[FRONT_WEAPON].id, player[0].items.weapon[FRONT_WEAPON].power,
		       player[0].items.weapon[REAR_WEAPON].id, player[0].items.weapon[REAR_WEAPON].power,
		       player[1].items.weapon[REAR_WEAPON].id, gun_weapons[0][0], gun_weapons[0][1], gun_weapons[0][2],
		       gun_weapons[1][0], gun_weapons[1][1], gun_weapons[1][2], player[0].items.special);
	}
}

static bool weapon_memory(uint port, Uint8 a, Uint8 b, Uint8 c)
{
	return gun_weapons[port][0] == a && gun_weapons[port][1] == b && gun_weapons[port][2] == c;
}

// Player 1's remembered pairs, each of one type
static bool sidekick_pairs(Uint8 a, Uint8 b, Uint8 c)
{
	const Uint8 types[3] = { a, b, c };
	for (unsigned int i = 0; i < 3; ++i)
		if (sidekick_memory[i].sidekick[0] != types[i] || sidekick_memory[i].sidekick[1] != types[i])
			return false;
	return true;
}

// Player 2's remembered series and levels, 0 0 when empty, with the pairs those levels give
static bool sidekick_series(const Uint8 entries[3][2])
{
	for (unsigned int i = 0; i < 3; ++i)
	{
		const RememberedSidekicks *entry = &sidekick_memory[i];
		if (entry->series != entries[i][0] || (entry->series && entry->level != entries[i][1]))
			return false;
		for (unsigned int side = 0; entry->series && side < 2; ++side)
			if (entry->sidekick[side] != optionSelect[entry->series][entry->level - 101][side])
				return false;
	}
	return true;
}

static bool player2_sidekicks(Uint8 series, Uint8 level)
{
	return player[1].items.sidekick_series == series && player[1].items.sidekick_level == level &&
	       player[1].items.sidekick[0] == optionSelect[series][level - 101][0] &&
	       player[1].items.sidekick[1] == optionSelect[series][level - 101][1];
}

// A capsule on top of the player, the only enemy slot in use
static void weapon_capsule(unsigned int number, int evalue)
{
	memset(enemyAvail, 1, sizeof(enemyAvail));
	memset(&enemy[0], 0, sizeof(enemy[0]));
	enemyAvail[0] = 0;
	enemy[0].ex = player[number - 1].x;
	enemy[0].ey = player[number - 1].y;
	enemy[0].evalue = evalue;
	JE_playerCollide(&player[number - 1], number);
	weapon_expect(enemyAvail[0] == 1, "capsule collected");
}

static void weapon_test_game(GameMode mode)
{
	JE_initPlayerData();
	game_mode = mode;
	twoPlayerMode = mode == GAME_TWO_PLAYER;
	onePlayerAction = mode == GAME_ARCADE || mode == GAME_SUPER_TYRIAN;
	superTyrian = mode == GAME_SUPER_TYRIAN;
	for (unsigned int i = 0; i < COUNTOF(player); ++i)
	{
		player[i].x = 100 + 60 * i;
		player[i].y = 150;
		player[i].cash = 0;
	}
}

// A level's power capsule (value -1 front, -2 rear) on top of a player, collected by the centre rule
static void power_capsule(unsigned int number, int evalue)
{
	memset(enemyAvail, 1, sizeof(enemyAvail));
	memset(&enemy[0], 0, sizeof(enemy[0]));
	enemyAvail[0] = 0;
	enemy[0].scoreitem = true;
	enemy[0].enemycycle = 1;
	enemy[0].ex = player[number - 1].x;
	enemy[0].ey = player[number - 1].y;
	enemy[0].evalue = evalue;
	player[number - 1].ship_sheet = NULL;
	JE_playerCollide(&player[number - 1], number);
	weapon_expect(enemyAvail[0] == 1, "power capsule collected");
}

// The capsule a death dropped, if any: its enemy slot
static int death_drop_slot(void)
{
	for (int i = 0; i < 100; ++i)
		if (enemyAvail[i] != 1 && enemy[i].death_drop)
			return i;
	return -1;
}

static void weapon_test_lives(void)
{
	// 2 Player Arcade: three lives each, apart from power; a level's front capsule is player 1's life, the rear one
	// player 2's, whoever collects it.
	weapon_test_game(GAME_TWO_PLAYER);
	bind_player_lives();
	weapon_expect(arcade_lives_rules() && *player[0].lives == 3 && *player[1].lives == 3 &&
	              player[0].items.weapon[FRONT_WEAPON].power == 1, "a new game: three lives each at power 1");
	power_capsule(2, -1);
	power_capsule(1, -2);
	weapon_expect(*player[0].lives == 4 && *player[1].lives == 4 && player[0].items.weapon[FRONT_WEAPON].power == 1 &&
	              player[1].items.weapon[REAR_WEAPON].power == 1, "power capsules give their owners lives, not power");
	player[0].arcade_lives = ARCADE_LIVES_MAX;
	player[0].cash = 0;
	power_capsule(1, -1);
	weapon_expect(*player[0].lives == ARCADE_LIVES_MAX && player[0].cash == 1000, "at nine lives a life capsule gives 1000 cash");

	// A death takes a level of the main gun at once; the respawn drops it 50 above the ship as the weapon's capsule,
	// which gives the level and the weapon back even after a switch.
	memset(enemyAvail, 1, sizeof(enemyAvail));
	player[0].arcade_lives = 3;
	player[0].items.weapon[FRONT_WEAPON].power = 5;
	lose_level_on_death(&player[0]);
	weapon_expect(player[0].items.weapon[FRONT_WEAPON].power == 4 && player[0].lost_level_weapon == 1 && death_drop_slot() < 0,
	              "a death takes the level at once and drops nothing yet");
	drop_lost_level(&player[0]);
	const int slot = death_drop_slot();
	weapon_expect(slot >= 0 && enemy[slot].evalue == 30001 && enemy[slot].ex + mapX2Ofs == player[0].x - 8 &&
	              enemy[slot].ey == player[0].y - 50 && player[0].lost_level_weapon == 0, "the respawn drops the gun's capsule above the ship");
	const struct JE_SingleEnemyType drop = slot >= 0 ? enemy[slot] : enemy[0];
	weapon_capsule(1, 30002);  // uses enemy slot 0
	weapon_expect(player[0].items.weapon[FRONT_WEAPON].id == 2 && player[0].items.weapon[FRONT_WEAPON].power == 4,
	              "another weapon's capsule leaves the level");
	if (slot >= 0)
	{
		memset(enemyAvail, 1, sizeof(enemyAvail));
		enemy[slot] = drop;
		enemyAvail[slot] = 2;
		enemy[slot].enemycycle = 1;
		enemy[slot].mapoffset = 0;
		enemy[slot].ex = player[0].x;
		enemy[slot].ey = player[0].y;
		player[0].ship_sheet = NULL;
		JE_playerCollide(&player[0], 1);
		weapon_expect(enemyAvail[slot] == 1 && player[0].items.weapon[FRONT_WEAPON].id == 1 &&
		              player[0].items.weapon[FRONT_WEAPON].power == 5, "the dropped capsule gives the level and its weapon back");
	}
	memset(enemyAvail, 1, sizeof(enemyAvail));
	player[1].arcade_lives = 2;
	player[1].items.weapon[REAR_WEAPON].power = 3;
	lose_level_on_death(&player[1]);
	drop_lost_level(&player[1]);
	weapon_expect(player[1].items.weapon[REAR_WEAPON].power == 2 && death_drop_slot() >= 0 &&
	              enemy[death_drop_slot()].evalue == 31015, "player 2's death drops a level of the rear gun");
	// A level ending before the respawn gives the level back.
	player[1].items.weapon[REAR_WEAPON].power = 3;
	lose_level_on_death(&player[1]);
	return_undropped_levels();
	weapon_expect(player[1].items.weapon[REAR_WEAPON].power == 3 && player[1].lost_level_weapon == 0,
	              "a level that ends before the respawn returns the level");

	// The last life goes out with its power and drops nothing; the owner's life capsule brings them back without a drop.
	memset(enemyAvail, 1, sizeof(enemyAvail));
	player[0].arcade_lives = 1;
	lose_level_on_death(&player[0]);
	drop_lost_level(&player[0]);
	weapon_expect(player[0].items.weapon[FRONT_WEAPON].power == 5 && death_drop_slot() < 0, "the last life keeps its power");
	player[0].is_alive = false;
	power_capsule(2, -1);
	weapon_expect(*player[0].lives == 2, "player 1's life capsule brings player 1 back");
	player[0].is_alive = true;
	memset(enemyAvail, 1, sizeof(enemyAvail));
	player[0].arcade_lives = 3;
	player[0].items.weapon[FRONT_WEAPON].power = 1;
	lose_level_on_death(&player[0]);
	weapon_expect(player[0].items.weapon[FRONT_WEAPON].power == 1 && player[0].lost_level_weapon == 0, "level 1 loses nothing");
	player[0].items.weapon[FRONT_WEAPON].power = 5;
	player[0].items.weapon[FRONT_WEAPON].id = 25;  // HotDog Front: no capsule
	lose_level_on_death(&player[0]);
	weapon_expect(player[0].items.weapon[FRONT_WEAPON].power == 5 && player[0].lost_level_weapon == 0,
	              "a weapon without a capsule loses no level");

	// Saves keep the lives; a save without them starts at three.
	player[0].arcade_lives = 5;
	player[1].arcade_lives = 2;
	saveLevel = 3;
	save_store(0, "LIVES TEST");
	player[0].arcade_lives = player[1].arcade_lives = 7;
	saves_read();
	save_load(PAGE_TWO_PLAYER, 0);
	weapon_expect(player[0].arcade_lives == 5 && player[1].arcade_lives == 2, "a save keeps the lives");

	// 1 Player Arcade: the front capsule gives a life, the rear one still powers the rear gun.
	weapon_test_game(GAME_ARCADE);
	bind_player_lives();
	player[0].items.weapon[REAR_WEAPON].id = 5;
	power_capsule(1, -1);
	power_capsule(1, -2);
	weapon_expect(*player[0].lives == 4 && player[0].items.weapon[REAR_WEAPON].power == 2 &&
	              player[0].items.weapon[FRONT_WEAPON].power == 1, "one player: a front life, a rear power-up");

	// The original lives, which are the main gun's power, stay in recordings, network games and the other modes.
	record_demo = true;
	bind_player_lives();
	power_capsule(1, -1);
	weapon_expect(!arcade_lives_rules() && *player[0].lives == 2 && player[0].items.weapon[FRONT_WEAPON].power == 2,
	              "recordings keep lives as power");
	record_demo = false;
	isNetworkGame = true;
	weapon_expect(!arcade_lives_rules(), "network games keep lives as power");
	isNetworkGame = false;
	game_mode = GAME_FULL;
	weapon_expect(!arcade_lives_rules(), "the full game keeps lives as power");
	game_mode = GAME_ARCADE;
	bind_player_lives();
}

static void weapon_test_sidekicks(void)
{
	// 1 Player Arcade: player 1's last three pairs, most recent first; a capsule sets both sides to its type.
	weapon_test_game(GAME_ARCADE);
	weapon_expect(arcade_sidekick_rules() && !switch_sidekicks(), "without sidekicks Y switches nothing");
	weapon_capsule(1, 32001);
	weapon_expect(!switch_sidekicks() && player[0].items.sidekick[0] == 1 && player[0].items.sidekick[1] == 1,
	              "one remembered pair switches nowhere");
	weapon_capsule(1, 32002);
	weapon_capsule(1, 32003);
	weapon_expect(sidekick_pairs(3, 2, 1), "the replaced sidekicks stay remembered");
	weapon_capsule(1, 32004);
	weapon_expect(sidekick_pairs(4, 3, 2), "a fourth pair pushes out the oldest");
	weapon_capsule(1, 32002);
	weapon_expect(sidekick_pairs(2, 4, 3) && player[0].items.sidekick[0] == 2, "a remembered pair moves to the front");
	static const Uint8 cycle[] = { 4, 3, 2 };
	for (unsigned int i = 0; i < COUNTOF(cycle); ++i)
		weapon_expect(switch_sidekicks() && player[0].items.sidekick[0] == cycle[i] && player[0].items.sidekick[1] == cycle[i] &&
		              sidekick_pairs(2, 4, 3), "Y goes round the memory without reordering it");

	// Y leaves each pair's ammo and charge as they were, with no refill on the way back; a level start fills them.
	Uint8 ammo_type = 0;
	for (Uint8 id = 1; id <= OPTION_NUM && !ammo_type; ++id)
		if (options[id].ammo > 1)
			ammo_type = id;
	const Uint8 other_type = ammo_type == 1 ? 2 : 1;
	weapon_test_game(GAME_ARCADE);
	weapon_capsule(1, 32000 + ammo_type);
	weapon_capsule(1, 32000 + other_type);
	weapon_expect(ammo_type && switch_sidekicks() && player[0].items.sidekick[0] == ammo_type &&
	              player[0].sidekick[0].ammo == options[ammo_type].ammo, "a pair a capsule replaced comes back as it was left");
	player[0].sidekick[0].ammo = 1;
	player[0].sidekick[1].ammo = 0;
	player[0].sidekick[0].ammo_refill_ticks = 7;
	player[0].sidekick[1].charge = 1;
	player[0].sidekick[1].charge_ticks = 5;
	weapon_expect(switch_sidekicks() && player[0].items.sidekick[0] == other_type, "Y switches away from the spent pair");
	weapon_expect(switch_sidekicks() && player[0].items.sidekick[0] == ammo_type && player[0].sidekick[0].ammo == 1 &&
	              player[0].sidekick[1].ammo == 0 && player[0].sidekick[0].ammo_refill_ticks == 7 &&
	              player[0].sidekick[1].charge == 1 && player[0].sidekick[1].charge_ticks == 5,
	              "switching back keeps the ammo, the refill timer and the charge");
	switch_sidekicks();
	refill_remembered_sidekicks();
	weapon_expect(switch_sidekicks() && player[0].sidekick[0].ammo == options[ammo_type].ammo &&
	              player[0].sidekick[1].ammo == options[ammo_type].ammo, "a level start fills the remembered sidekicks");

	// 2 Player Arcade: player 2's series, each with its level; the current series' capsule levels it up, to 103 at most.
	weapon_test_game(GAME_TWO_PLAYER);
	weapon_capsule(2, 32001);
	weapon_capsule(2, 32001);
	weapon_expect(player2_sidekicks(1, 102), "the current series' capsule levels it up");
	weapon_capsule(2, 32002);
	weapon_capsule(2, 32004);
	weapon_expect(player2_sidekicks(4, 101) && sidekick_series((const Uint8[3][2]){ { 4, 101 }, { 2, 101 }, { 1, 102 } }),
	              "a new series starts at its first level, in front");
	weapon_expect(switch_sidekicks() && player2_sidekicks(2, 101) && switch_sidekicks() && player2_sidekicks(1, 102) &&
	              sidekick_series((const Uint8[3][2]){ { 4, 101 }, { 2, 101 }, { 1, 102 } }), "Y keeps each series' level");
	weapon_expect(switch_sidekicks() && player2_sidekicks(4, 101), "Y wraps to the newest series");
	weapon_capsule(2, 32001);
	weapon_expect(player2_sidekicks(1, 102) && sidekick_series((const Uint8[3][2]){ { 1, 102 }, { 4, 101 }, { 2, 101 } }),
	              "a remembered series' capsule brings it back at its level");
	const bool no_guns[2] = { false, false };
	const bool lb[2] = { true, false }, rb[2] = { false, true };
	joystick_switch_presses(1, no_guns, true);
	joystick_switch_presses(2, no_guns, true);
	weapon_expect(player2_sidekicks(1, 102), "Y switches nothing in two-player games");
	joystick_switch_presses(1, rb, false);
	weapon_expect(player2_sidekicks(1, 102), "player 1's RB leaves player 2's sidekicks");
	joystick_switch_presses(2, rb, false);
	weapon_expect(player2_sidekicks(4, 101), "player 2's RB switches player 2's sidekicks");
	joystick_switch_presses(2, lb, false);
	weapon_expect(player2_sidekicks(4, 101), "player 2's LB leaves the sidekicks");

	// The memory goes into the save and comes back with it.
	saveLevel = 3;
	save_store(0, "SIDEKICK TEST");
	memset(sidekick_memory, 0, sizeof(sidekick_memory));
	saves_read();
	save_load(PAGE_TWO_PLAYER, 0);
	weapon_expect(sidekick_series((const Uint8[3][2]){ { 1, 102 }, { 4, 101 }, { 2, 101 } }) && !sidekick_memory[0].kept,
	              "a save keeps the series and levels");
	weapon_test_game(GAME_ARCADE);
	weapon_capsule(1, 32003);
	weapon_capsule(1, 32001);
	save_store(0, "SIDEKICK TEST");
	memset(sidekick_memory, 0, sizeof(sidekick_memory));
	saves_read();
	save_load(PAGE_ARCADE, 0);
	weapon_expect(sidekick_pairs(1, 3, 0), "a save keeps player 1's pairs");
	// A bad sidekicks key loads the save without the memory.
	static char text[1 << 16];
	FILE *file = dir_fopen(get_user_directory(), "saves.cfg", "r");
	const size_t size = file ? fread(text, 1, sizeof(text) - 1, file) : 0;
	if (file)
		fclose(file);
	text[size] = '\0';
	char *const value = strstr(text, "'sidekicks' '1 1 3 3 0 0'");
	if (value && (file = dir_fopen(get_user_directory(), "saves.cfg", "w")))
	{
		fwrite(text, 1, value - text, file);
		fputs("'sidekicks' '1 99 3 3 0 0'", file);
		fputs(value + strlen("'sidekicks' '1 1 3 3 0 0'"), file);
		fclose(file);
	}
	saves_read();
	save_load(PAGE_ARCADE, 0);
	weapon_expect(value && save_row(PAGE_ARCADE, 0) && sidekick_pairs(0, 0, 0), "a bad sidekicks key leaves the save without them");

	// Recordings and network games keep the original rules: no memory, and another series starts at its first level.
	weapon_test_game(GAME_TWO_PLAYER);
	weapon_capsule(2, 32001);
	weapon_capsule(2, 32001);
	weapon_capsule(2, 32002);
	for (unsigned int rule = 0; rule < 2; ++rule)
	{
		record_demo = rule == 0;
		isNetworkGame = rule == 1;
		weapon_capsule(2, 32001);
		joystick_switch_presses(2, rb, false);
		weapon_expect(!arcade_sidekick_rules() && player2_sidekicks(1, 101) &&
		              sidekick_series((const Uint8[3][2]){ { 2, 101 }, { 1, 102 }, { 0, 0 } }),
		              rule == 0 ? "recordings keep the original sidekicks and RB" : "network games keep the original sidekicks and RB");
		weapon_capsule(2, 32002);
	}
	record_demo = false;
	isNetworkGame = false;
	JE_initPlayerData();
	weapon_expect(sidekick_memory[0].sidekick[0] == 0 && sidekick_memory[0].series == 0, "a new game clears the sidekicks");
}

static void weapon_test_run(void)
{
	if (!getenv("OPENTYRIAN_WEAPON_TEST")) return;
	setvbuf(stdout, NULL, _IOLBF, 0);
	JE_initEpisode(1);

	// 1 Player Arcade: three new weapons, then a remembered one comes back to the front.
	weapon_test_game(GAME_ARCADE);
	weapon_expect(arcade_weapon_rules() && weapon_memory(FRONT_WEAPON, 0, 0, 0), "a new game remembers nothing");
	weapon_capsule(1, 30002);
	weapon_capsule(1, 30003);
	weapon_expect(weapon_memory(FRONT_WEAPON, 3, 2, 1), "the replaced weapons stay remembered");
	weapon_capsule(1, 30004);
	weapon_expect(weapon_memory(FRONT_WEAPON, 4, 3, 2), "a fourth weapon pushes out the oldest");
	weapon_capsule(1, 30002);
	weapon_expect(player[0].items.weapon[FRONT_WEAPON].id == 2 && weapon_memory(FRONT_WEAPON, 2, 4, 3) &&
	              player[0].items.weapon[FRONT_WEAPON].power == 1, "a remembered weapon moves to the front");

	// Presses go to the next older weapon and wrap, keeping the power and setting the capsule's special weapon.
	player[0].items.weapon[FRONT_WEAPON].power = 4;
	static const Uint8 cycle[] = { 4, 3, 2 };
	for (unsigned int i = 0; i < COUNTOF(cycle); ++i)
	{
		weapon_expect(switch_gun_weapon(FRONT_WEAPON) && player[0].items.weapon[FRONT_WEAPON].id == cycle[i] &&
		              player[0].items.weapon[FRONT_WEAPON].power == 4 &&
		              player[0].items.special == specialArcadeWeapon[cycle[i] - 1] && weapon_memory(FRONT_WEAPON, 2, 4, 3),
		              "a switch cycles the memory with the gun's power and the special weapon");
	}

	// The current weapon's capsule is worth four purple balls, carried past a level, and 1000 more cash at the maximum.
	calc_purple_balls_needed(&player[0]);
	weapon_capsule(1, 30002);
	weapon_expect(player[0].items.weapon[FRONT_WEAPON].power == 4 && player[0].purple_balls_needed == 4 &&
	              weapon_memory(FRONT_WEAPON, 2, 4, 3), "the current weapon's capsule adds four of level 4's eight balls");
	weapon_capsule(1, 30002);
	weapon_expect(player[0].items.weapon[FRONT_WEAPON].power == 5 && player[0].purple_balls_needed == 12,
	              "a second capsule completes the level");
	player[0].items.weapon[FRONT_WEAPON].power = 1;
	calc_purple_balls_needed(&player[0]);
	weapon_capsule(1, 30002);
	weapon_expect(player[0].items.weapon[FRONT_WEAPON].power == 3 && player[0].purple_balls_needed == 3,
	              "at level 1 a capsule's balls carry through two levels");
	player[0].items.weapon[FRONT_WEAPON].power = 11;
	player[0].cash = 0;
	weapon_capsule(1, 30002);
	weapon_expect(player[0].items.weapon[FRONT_WEAPON].power == 11 && player[0].cash == 1000 + 250,
	              "at the maximum the current weapon's capsule gives 1000 cash");

	// The rear gun has its own memory; None is never remembered.
	weapon_capsule(1, 31005);
	weapon_capsule(1, 31006);
	// Its capsules fill its own progress and leave the front gun's purple balls.
	player[0].items.weapon[REAR_WEAPON].power = 2;
	reset_rear_balls(&player[0]);
	const uint front_balls = player[0].purple_balls_needed;
	weapon_capsule(1, 31006);
	weapon_expect(player[0].items.weapon[REAR_WEAPON].power == 3 && player[0].rear_balls_needed == 2 &&
	              player[0].purple_balls_needed == front_balls, "one player's rear capsule fills the rear gun's own progress");
	player[0].items.weapon[REAR_WEAPON].power = 1;
	weapon_expect(weapon_memory(REAR_WEAPON, 6, 5, 0) && switch_gun_weapon(REAR_WEAPON) &&
	              player[0].items.weapon[REAR_WEAPON].id == 5, "the rear gun remembers and switches on its own");

	// Recordings keep the original rules: no memory, and the current weapon's capsule leaves the power.
	record_demo = true;
	player[0].items.weapon[FRONT_WEAPON].power = 5;
	weapon_capsule(1, 30002);
	weapon_capsule(1, 30007);
	weapon_expect(!arcade_weapon_rules() && player[0].items.weapon[FRONT_WEAPON].power == 5 &&
	              player[0].items.weapon[FRONT_WEAPON].id == 7 && weapon_memory(FRONT_WEAPON, 2, 4, 3),
	              "recordings play by the original rules");
	record_demo = false;
	static const GameMode original[] = { GAME_FULL, GAME_SUPER_ARCADE, GAME_TIMED };
	for (unsigned int i = 0; i < COUNTOF(original); ++i)
	{
		game_mode = original[i];
		weapon_expect(!arcade_weapon_rules(), "story, Super Arcade and timed battle keep the original rules");
	}

	// 2 Player Arcade: the rear gun is player 2's.
	weapon_test_game(GAME_TWO_PLAYER);
	weapon_capsule(2, 31007);
	weapon_expect(player[1].items.weapon[REAR_WEAPON].id == 7 && weapon_memory(REAR_WEAPON, 7, 15, 0) &&
	              switch_gun_weapon(REAR_WEAPON) && player[1].items.weapon[REAR_WEAPON].id == 15 &&
	              player[0].items.weapon[REAR_WEAPON].id == 0, "player 2 switches the rear gun");
	const bool lb[2] = { true, false }, rb[2] = { false, true };
	joystick_switch_presses(2, rb, false);
	weapon_expect(player[1].items.weapon[REAR_WEAPON].id == 15, "player 2's RB leaves the rear gun");
	joystick_switch_presses(2, lb, false);
	weapon_expect(player[1].items.weapon[REAR_WEAPON].id == 7, "player 2's LB switches the rear gun");

	// The memory goes into the save and comes back with it; a new game clears it.
	saveLevel = 3;
	save_store(0, "WEAPON TEST");
	memset(gun_weapons, 0, sizeof(gun_weapons));
	saves_read();
	save_load(PAGE_TWO_PLAYER, 0);
	weapon_expect(weapon_memory(REAR_WEAPON, 7, 15, 0) && weapon_memory(FRONT_WEAPON, 0, 0, 0), "a save keeps the memory");
	JE_initPlayerData();
	weapon_expect(weapon_memory(REAR_WEAPON, 0, 0, 0), "a new game clears the memory");
	weapon_test_sidekicks();
	weapon_test_lives();

	// LB and RB of an Xbox pad switch the guns, unless an action uses them
	SDL_VirtualJoystickDesc pad;
	SDL_INIT_INTERFACE(&pad);
	pad.type = SDL_JOYSTICK_TYPE_GAMEPAD;
	pad.vendor_id = 0x045e;
	pad.product_id = 0x02e0;
	pad.naxes = 6;
	pad.nbuttons = 11;
	pad.nhats = 1;
	pad.name = "Weapon Test Gamepad";
	if (!ignore_joystick) deinit_joysticks();
	ignore_joystick = false;
	weapon_expect(SDL_InitSubSystem(SDL_INIT_JOYSTICK), "joysticks initialised");
	SDL_JoystickID pad_a = SDL_AttachVirtualJoystick(&pad);
	weapon_expect(pad_a != 0, "virtual pad attached");
	init_joysticks();
	weapon_expect(joysticks == 1 && joystick[0].switch_button[0] == 9 && joystick[0].switch_button[1] == 10,
	              "LB and RB are the pad's buttons 9 and 10");
	if (joysticks == 1)
	{
		SDL_SetJoystickVirtualButton(joystick[0].handle, 9, true);
		poll_joystick(0);
		const bool lb = joystick[0].switch_pressed[0] && !joystick[0].switch_pressed[1];
		poll_joystick(0);
		weapon_expect(lb && !joystick[0].switch_pressed[0], "a press of LB switches the front gun once");
		SDL_SetJoystickVirtualButton(joystick[0].handle, 9, false);
		SDL_SetJoystickVirtualButton(joystick[0].handle, 10, true);
		poll_joystick(0);
		weapon_expect(joystick[0].switch_pressed[1] && !joystick[0].switch_pressed[0], "a press of RB switches the rear gun");
		SDL_SetJoystickVirtualButton(joystick[0].handle, 10, false);
		poll_joystick(0);
		joystick[0].assignment[JOY_ASSIGNMENT(JOY_LEFT_SIDEKICK)][1] = (Joystick_assignment){ .type = BUTTON, .num = 10 };  // RB also fires the left sidekick
		SDL_SetJoystickVirtualButton(joystick[0].handle, 10, true);
		poll_joystick(0);
		weapon_expect(!joystick[0].switch_pressed[1], "an assigned RB stays the action's");
		SDL_SetJoystickVirtualButton(joystick[0].handle, 10, false);
		joystick[0].assignment[JOY_ASSIGNMENT(JOY_LEFT_SIDEKICK)][1].type = NONE;
		poll_joystick(0);

		// The triggers fire the sidekicks and X drops a super bomb, RB and LB none; a sidekick drops one only under the
		// original rules.
		static const struct { const char *name; int axis, button; bool left, right, bomb, original_bomb; } presses[] = {
			{ "LT", 4, -1, true, false, false, true }, { "RT", 5, -1, false, true, false, true },
			{ "X", -1, 2, false, false, true, false }, { "RB", -1, 10, false, false, false, false },
			{ "LB", -1, 9, false, false, false, false },
		};
		for (unsigned int i = 0; i < COUNTOF(presses); ++i)
		{
			if (presses[i].axis >= 0)
				SDL_SetJoystickVirtualAxis(joystick[0].handle, presses[i].axis, SDL_JOYSTICK_AXIS_MAX);
			else
				SDL_SetJoystickVirtualButton(joystick[0].handle, presses[i].button, true);
			poll_joystick(0);
			for (unsigned int original = 0; original < 2; ++original)
			{
				record_demo = original;
				clear_player_buttons();
				joystick_player_buttons(0);
				char what[96];
				snprintf(what, sizeof(what), "%s fires %s%s under the %s rules", presses[i].name,
				         presses[i].left ? "the left sidekick" : presses[i].right ? "the right sidekick" : "no sidekick",
				         (original ? presses[i].original_bomb : presses[i].bomb) ? " and drops a bomb" : "",
				         original ? "original" : "2046");
				weapon_expect(button[1] == presses[i].left && button[2] == presses[i].right &&
				              superbomb_input() == (original ? presses[i].original_bomb : presses[i].bomb), what);
			}
			record_demo = false;
			if (presses[i].axis >= 0)
				SDL_SetJoystickVirtualAxis(joystick[0].handle, presses[i].axis, SDL_JOYSTICK_AXIS_MIN);
			else
				SDL_SetJoystickVirtualButton(joystick[0].handle, presses[i].button, false);
			poll_joystick(0);
		}
		// X assigned to fire in the joystick menu leaves the super bomb, and the sidekicks don't take it over.
		assign_joystick_input(0, JOY_ASSIGNMENT(JOY_FIRE), &(Joystick_assignment){ .type = BUTTON, .num = 2 });
		SDL_SetJoystickVirtualButton(joystick[0].handle, 2, true);
		poll_joystick(0);
		clear_player_buttons();
		joystick_player_buttons(0);
		weapon_expect(joystick[0].assignment[JOY_ASSIGNMENT(JOY_SUPERBOMB)][0].type == NONE && button[0] && !superbomb_input(),
		              "X moved to fire fires and drops no bomb");
		SDL_SetJoystickVirtualButton(joystick[0].handle, 2, false);
		SDL_SetJoystickVirtualAxis(joystick[0].handle, 4, SDL_JOYSTICK_AXIS_MAX);
		poll_joystick(0);
		clear_player_buttons();
		joystick_player_buttons(0);
		weapon_expect(button[1] && !superbomb_input(), "LT then fires the left sidekick and drops no bomb");
		SDL_SetJoystickVirtualAxis(joystick[0].handle, 4, SDL_JOYSTICK_AXIS_MIN);
		poll_joystick(0);
		clear_player_buttons();
	}

	// Two-player devices: the connected gamepads first, then the keyboard, then the mouse, at a new or loaded game and
	// at every connection or disconnection; a player's own choice holds until then.
	weapon_test_game(GAME_TWO_PLAYER);
	SDL_DetachVirtualJoystick(pad_a);
	refresh_joysticks();
	weapon_expect(joysticks == 0 && inputDevice[0] == 1 && inputDevice[1] == 2, "no pads: keyboard, then mouse");
	pad_a = SDL_AttachVirtualJoystick(&pad);
	refresh_joysticks();
	weapon_expect(inputDevice[0] == 3 && inputDevice[1] == 1, "one pad: the pad, then the keyboard");
	inputDevice[0] = 2, inputDevice[1] = 3;  // chosen in the shop's 2-player menu
	poll_joysticks();
	weapon_expect(inputDevice[0] == 2 && inputDevice[1] == 3, "a player's choice holds");
	const SDL_JoystickID pad_b = SDL_AttachVirtualJoystick(&pad);
	refresh_joysticks();
	weapon_expect(inputDevice[0] == 3 && inputDevice[1] == 4, "two pads: joysticks 1 and 2");
	inputDevice[0] = 1, inputDevice[1] = 2;  // saved with the keyboard and the mouse
	saveLevel = 3;
	save_store(0, "DEVICES");
	save_load(PAGE_TWO_PLAYER, 0);
	weapon_expect(inputDevice[0] == 3 && inputDevice[1] == 4, "a resumed keyboard-and-mouse save takes the pads");
	SDL_DetachVirtualJoystick(pad_a);
	refresh_joysticks();
	weapon_expect(joysticks == 1 && inputDevice[0] == 3 && inputDevice[1] == 1, "a pad disconnects: the other, then the keyboard");
	SDL_DetachVirtualJoystick(pad_b);
	refresh_joysticks();
	weapon_expect(inputDevice[0] == 1 && inputDevice[1] == 2, "the last pad disconnects: keyboard, then mouse");
	// Devices SDL doesn't map as gamepads aren't opened: they take no player.
	SDL_VirtualJoystickDesc receiver, stick;
	SDL_INIT_INTERFACE(&receiver);
	receiver.type = SDL_JOYSTICK_TYPE_UNKNOWN;
	receiver.nbuttons = 2;
	receiver.name = "Keyboard Receiver";
	SDL_INIT_INTERFACE(&stick);
	stick.type = SDL_JOYSTICK_TYPE_UNKNOWN;
	stick.naxes = 2;
	stick.nbuttons = 4;
	stick.name = "Arcade Stick";
	const SDL_JoystickID receiver_id = SDL_AttachVirtualJoystick(&receiver);
	refresh_joysticks();
	weapon_expect(joysticks == 0 && inputDevice[0] == 1 && inputDevice[1] == 2, "a device without sticks takes no player");
	const SDL_JoystickID stick_id = SDL_AttachVirtualJoystick(&stick);
	refresh_joysticks();
	weapon_expect(joysticks == 0 && inputDevice[0] == 1 && inputDevice[1] == 2, "an unmapped arcade stick isn't opened");
	pad_a = SDL_AttachVirtualJoystick(&pad);
	refresh_joysticks();
	weapon_expect(joysticks == 1 && inputDevice[0] == 3 && inputDevice[1] == 1, "a gamepad beside them is joystick 1");
	SDL_DetachVirtualJoystick(pad_a);
	SDL_DetachVirtualJoystick(stick_id);
	SDL_DetachVirtualJoystick(receiver_id);
	refresh_joysticks();

	// A level starts with the ships as they are now, which the shop may have changed since the last draw.
	player[0].ship_sheet = NULL;
	player[0].ship_graphic = player[0].ship_frame = -1;
	player[0].items.ship = 2;
	JE_getShipInfo();
	reset_drawn_ships();
	weapon_expect(player[0].ship_sheet == shipGrPtr && player[0].ship_graphic == shipGr && player[0].ship_frame == shipGr,
	              "level start shows the current ship unbanked");

	// Pickup reach: a coin counts once its pixels in the spin phase drawn touch the ship's, here the unbanked USP Talon;
	// under the original rules, which recordings keep, once its centre is inside the ship's 24x28 box.
	enum { WIDE_COIN = 7, NARROW_COIN = 10 };  // spriteSheet11 frames of the 25-credit coin: full disc, edge-on
	static const struct { Uint16 frame; int dx, dy; bool touch, centre; const char *where; } reach[] = {
		{ WIDE_COIN, -10, -10, false, true, "at the box's empty corner beside the nose" },
		{ WIDE_COIN, -15, 5, true, false, "touching the wing tip outside the box" },
		{ WIDE_COIN, -16, 5, false, false, "a pixel beyond the wing tip" },
		{ NARROW_COIN, -11, 5, false, true, "edge-on beside the wing" },
		{ NARROW_COIN, -10, 5, true, true, "edge-on touching the wing" },
		{ WIDE_COIN, -11, 5, true, true, "whole where the edge-on coin misses" },
	};
	weapon_test_game(GAME_ARCADE);
	JE_getShipInfo();
	player[0].ship_sheet = shipGrPtr;
	player[0].ship_graphic = shipGr;
	player[0].ship_frame = shipGr;
	for (unsigned int original = 0; original < 2; ++original)
	{
		record_demo = original;
		for (unsigned int i = 0; i < COUNTOF(reach); ++i)
		{
			memset(enemyAvail, 1, sizeof(enemyAvail));
			memset(&enemy[0], 0, sizeof(enemy[0]));
			enemyAvail[0] = 0;
			enemy[0].scoreitem = true;
			enemy[0].sprite2s = &spriteSheet11;
			enemy[0].enemycycle = 1;
			enemy[0].egr[0] = reach[i].frame;
			enemy[0].evalue = 25;  // cash
			enemy[0].ex = player[0].x + reach[i].dx;
			enemy[0].ey = player[0].y + reach[i].dy;
			player[0].cash = 0;
			JE_playerCollide(&player[0], 1);
			const bool expected = original ? reach[i].centre : reach[i].touch;
			char what[128];
			snprintf(what, sizeof(what), "%s rule, coin %s (%+d,%+d) %s", original ? "centre" : "touch", reach[i].where,
			         reach[i].dx, reach[i].dy, expected ? "collected" : "left");
			weapon_expect((enemyAvail[0] == 1) == expected && player[0].cash == (expected ? 25u : 0u), what);
		}
	}
	record_demo = false;

	printf(weapon_failures ? "weapon-test: %u of %u checks failed\n" : "weapon-test: pass %u checks\n",
	       weapon_failures ? weapon_failures : weapon_checks, weapon_checks);
	exit(weapon_failures ? EXIT_FAILURE : EXIT_SUCCESS);
}
