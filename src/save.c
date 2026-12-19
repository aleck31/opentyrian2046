/*
 * OpenTyrian: A modern cross-platform port of Tyrian
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the
 * GNU General Public License as published by the Free Software Foundation; either version 2 of the
 * License, or (at your option) any later version.
 */
#include "save.h"

#include "config.h"
#include "config_file.h"
#include "episodes.h"
#include "file.h"
#include "joystick.h"
#include "lvlmast.h"
#include "mainint.h"
#include "mtrand.h"
#include "opentyr.h"
#include "player.h"
#include "varz.h"

#include <errno.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#if defined(TARGET_WIN32) && !defined(__DJGPP__)
#include <direct.h>
#else
#include <unistd.h>
#endif

SaveFile saves;

enum { SAVES_VERSION = 1 };
static const char *const mode_names[GAME_MODE_COUNT] = { "full", "arcade", "two player", "super arcade", "super tyrian", "timed" };
static const char *const page_names[PAGE_COUNT] = { "full", "two-player", "arcade" };
// Optional: a game without them remembers no weapons, or no sidekicks.
static const char *const weapon_keys[2] = { "front weapons", "rear weapons" };
static const char *const sidekicks_key = "sidekicks";
static const struct { const char *key; size_t offset; } item_fields[] = {
	{ "ship", offsetof(SaveItems, ship) },
	{ "front", offsetof(SaveItems, front) },
	{ "rear", offsetof(SaveItems, rear) },
	{ "super arcade", offsetof(SaveItems, super_arcade_mode) },
	{ "left sidekick", offsetof(SaveItems, sidekick[0]) },
	{ "right sidekick", offsetof(SaveItems, sidekick[1]) },
	{ "generator", offsetof(SaveItems, generator) },
	{ "shield", offsetof(SaveItems, shield) },
	{ "special", offsetof(SaveItems, special) },
	{ "sidekick level", offsetof(SaveItems, sidekick_level) },
	{ "sidekick series", offsetof(SaveItems, sidekick_series) },
};

GameMode game_mode;

GameMode game_mode_from_flags(void)
{
	if (twoPlayerMode)
		return GAME_TWO_PLAYER;
	if (timedBattleMode)
		return GAME_TIMED;
	if (superTyrian)
		return GAME_SUPER_TYRIAN;
	if (superArcadeMode != SA_NONE)
		return GAME_SUPER_ARCADE;
	return onePlayerAction ? GAME_ARCADE : GAME_FULL;
}

SavePage save_page(GameMode mode)
{
	switch (mode)
	{
	case GAME_FULL:
		return PAGE_FULL;
	case GAME_TWO_PLAYER:
		return PAGE_TWO_PLAYER;
	default:
		return PAGE_ARCADE;
	}
}

const SaveGame *save_row(SavePage page, unsigned int row)
{
	assert(page < PAGE_COUNT && row <= ROW_LATEST);
	const SaveGame *game = &saves.rows[page][row];
	return game->level ? game : NULL;
}

// Every value the game can store, within the tables it indexes.
bool save_valid(const SaveGame *game)
{
	if (game->mode >= GAME_MODE_COUNT || !game->level || game->level > 255 || game->episode < 1 ||
	    (game->mode == GAME_SUPER_ARCADE && (game->items[0].super_arcade_mode == SA_NONE || game->items[0].super_arcade_mode > SA_LASTSHIP)) ||
	    game->episode > EPISODE_AVAILABLE || game->initial_episode > EPISODE_AVAILABLE || game->cubes > 4 ||
	    game->secret_hint > 3 || game->power[0] > 11 || game->power[1] > 11)
		return false;
	for (unsigned int port = 0; port < COUNTOF(game->weapons); ++port)
		for (unsigned int i = 0; i < COUNTOF(game->weapons[port]); ++i)
			if (game->weapons[port][i] > PORT_NUM)
				return false;
	for (unsigned int i = 0; i < COUNTOF(game->items); ++i)
	{
		const SaveItems *items = &game->items[i];
		// Ships 91-100 are the shipedit ships of newsh$.shp.
		if (items->ship < 1 || (items->ship > SHIP_NUM && (items->ship <= 90 || items->ship > 100)) ||
		    items->front > PORT_NUM || items->rear > PORT_NUM ||
		    items->generator < 1 || items->generator > POWER_NUM || items->shield < 1 || items->shield > SHIELD_NUM ||
		    items->sidekick[0] > OPTION_NUM || items->sidekick[1] > OPTION_NUM || items->sidekick_series > OPTION_NUM ||
		    items->special > SPECIAL_NUM)
			return false;
	}
	return memchr(game->name, '\0', sizeof(game->name)) && memchr(game->level_name, '\0', sizeof(game->level_name));
}

/*** Playing a saved game ***/

static void items_from_player(SaveItems *out, const PlayerItems *items)
{
	*out = (SaveItems){ .front = items->weapon[FRONT_WEAPON].id, .rear = items->weapon[REAR_WEAPON].id,
	                    .super_arcade_mode = items->super_arcade_mode,
	                    .sidekick = { items->sidekick[LEFT_SIDEKICK], items->sidekick[RIGHT_SIDEKICK] },
	                    .generator = items->generator, .sidekick_level = items->sidekick_level,
	                    .sidekick_series = items->sidekick_series, .shield = items->shield, .special = items->special,
	                    .ship = items->ship };
}

static void items_to_player(PlayerItems *items, const SaveItems *in)
{
	items->weapon[FRONT_WEAPON].id = in->front;
	items->weapon[REAR_WEAPON].id = in->rear;
	items->super_arcade_mode = in->super_arcade_mode;
	items->sidekick[LEFT_SIDEKICK] = in->sidekick[0];
	items->sidekick[RIGHT_SIDEKICK] = in->sidekick[1];
	items->generator = in->generator;
	items->sidekick_level = in->sidekick_level;
	items->sidekick_series = in->sidekick_series;
	items->shield = in->shield;
	items->special = in->special;
	items->ship = in->ship;
}

static void store_game(SaveGame *game, const char *name)
{
	game->mode = game_mode;
	game->initial_difficulty = initialDifficulty;
	game->game_has_repeated = gameHasRepeated;
	game->levels_finished = levels_finished;
	game->level = saveLevel;
	for (uint p = 0; p < COUNTOF(game->lives); ++p)
		game->lives[p] = arcade_lives_rules() ? player[p].arcade_lives : 0;

	// Demo recording writes this byte into the demo header.
	if (superTyrian)
		player[0].items.super_arcade_mode = SA_SUPERTYRIAN;
	else if (superArcadeMode == SA_NONE && onePlayerAction)
		player[0].items.super_arcade_mode = SA_ARCADE;
	else
		player[0].items.super_arcade_mode = superArcadeMode;

	items_from_player(&game->items[0], &player[0].items);
	game->initial_episode = initial_episode_num;
	items_from_player(&game->items[1], twoPlayerMode ? &player[1].items : &player[0].last_items);

	game->cash[0] = (Sint32)player[0].cash;
	game->cash[1] = (Sint32)player[1].cash;

	memcpy(game->level_name, lastLevelName, sizeof(game->level_name));
	game->cubes = lastCubeMax;

	// After an episode's last level the save names that episode; loading it starts the next.
	if (strcmp(lastLevelName, "Completed") == 0)
		game->episode = episodeNum > 1 ? episodeNum - 1 : EPISODE_AVAILABLE;
	else
		game->episode = episodeNum;

	game->difficulty = difficultyLevel;
	game->secret_hint = secretHint;
	game->input[0] = inputDevice[0];
	game->input[1] = inputDevice[1];

	strlcpy(game->name, name, sizeof(game->name));

	// In two-player games, player 1's front and player 2's rear weapon.
	for (uint port = 0; port < 2; ++port)
		game->power[port] = player[twoPlayerMode ? port : 0].items.weapon[port].power;

	memcpy(game->weapons, gun_weapons, sizeof(game->weapons));
	for (unsigned int i = 0; i < COUNTOF(game->sidekicks); ++i)
	{
		const RememberedSidekicks *entry = &sidekick_memory[i];
		game->sidekicks[i][0] = twoPlayerMode ? entry->series : entry->sidekick[0];
		game->sidekicks[i][1] = twoPlayerMode ? (entry->series ? entry->level : 0) : entry->sidekick[1];
	}
}

void save_store(unsigned int row, const char *name)
{
	SaveGame *page = saves.rows[save_page(game_mode)];
	store_game(&page[row], name);
	if (row != ROW_LATEST)
		store_game(&page[ROW_LATEST], "LAST LEVEL    ");
	JE_saveConfiguration();
}

void save_delete(SavePage page, unsigned int row)
{
	assert(page < PAGE_COUNT && row < ROW_LATEST);
	memset(&saves.rows[page][row], 0, sizeof(saves.rows[page][row]));
	JE_saveConfiguration();
}

void save_checkpoint(void)
{
	if (game_mode == GAME_TIMED)
		return;
	store_game(&saves.rows[save_page(game_mode)][ROW_LATEST], "LAST LEVEL    ");
	JE_saveConfiguration();
}

void save_load(SavePage page, unsigned int row)
{
	const SaveGame *game = save_row(page, row);
	assert(game != NULL);

	game_mode = game->mode;
	superTyrian = game_mode == GAME_SUPER_TYRIAN;
	onePlayerAction = game_mode == GAME_ARCADE || game_mode == GAME_SUPER_ARCADE || superTyrian;
	twoPlayerMode = game_mode == GAME_TWO_PLAYER;
	superArcadeMode = game_mode == GAME_SUPER_ARCADE ? game->items[0].super_arcade_mode : SA_NONE;
	extraGame = false;
	galagaMode = false;
	timedBattleMode = false;

	initialDifficulty = game->initial_difficulty;
	gameHasRepeated = game->game_has_repeated;
	levels_finished = game->levels_finished;
	difficultyLevel = game->difficulty;

	items_to_player(&player[0].items, &game->items[0]);
	initial_episode_num = game->initial_episode;
	items_to_player(twoPlayerMode ? &player[1].items : &player[0].last_items, &game->items[1]);

	// Saves from before two-player sidekick levels.
	if (player[1].items.sidekick_level < 101)
	{
		player[1].items.sidekick_level = 101;
		player[1].items.sidekick_series = player[1].items.sidekick[LEFT_SIDEKICK];
	}

	player[0].cash = game->cash[0];
	player[1].cash = game->cash[1];

	mainLevel = game->level;
	cubeMax = game->cubes;
	lastCubeMax = cubeMax;

	secretHint = game->secret_hint;
	inputDevice[0] = game->input[0];
	inputDevice[1] = game->input[1];
	if (twoPlayerMode)
		resolve_input_devices();

	for (uint port = 0; port < 2; ++port)
		player[twoPlayerMode ? port : 0].items.weapon[port].power = game->power[port];
	// Saves without lives, from before the arcade lives rule or from other modes, start a game's lives over.
	for (uint p = 0; p < COUNTOF(game->lives); ++p)
		player[p].arcade_lives = game->lives[p] ? game->lives[p] : ARCADE_LIVES_START;
	memcpy(gun_weapons, game->weapons, sizeof(gun_weapons));
	memset(sidekick_memory, 0, sizeof(sidekick_memory));
	for (unsigned int i = 0; i < COUNTOF(sidekick_memory); ++i)
	{
		RememberedSidekicks *entry = &sidekick_memory[i];
		if (twoPlayerMode && game->sidekicks[i][0])
		{
			entry->series = game->sidekicks[i][0];
			entry->level = game->sidekicks[i][1];
			for (unsigned int side = 0; side < COUNTOF(entry->sidekick); ++side)
				entry->sidekick[side] = optionSelect[entry->series][entry->level - 101][side];
		}
		else if (!twoPlayerMode)
		{
			entry->sidekick[0] = game->sidekicks[i][0];
			entry->sidekick[1] = game->sidekicks[i][1];
		}
	}

	int episode = game->episode;

	memcpy(levelName, game->level_name, sizeof(levelName));

	// A save after an episode's last level starts the next episode; the last goes back to the first.
	if (strcmp(levelName, "Completed") == 0)
	{
		if (episode == EPISODE_AVAILABLE)
			episode = 1;
		else if (episode < EPISODE_AVAILABLE)
			episode++;
	}

	JE_initEpisode(episode);
	saveLevel = mainLevel;
	memcpy(lastLevelName, levelName, sizeof(levelName));
}

/*** saves.cfg ***/

static bool parse_numbers(const char *text, long *values, unsigned int count, long min, long max)
{
	for (unsigned int i = 0; i < count; ++i)
	{
		char *end;
		errno = 0;
		values[i] = strtol(text, &end, 10);
		if (end == text || errno || values[i] < min || values[i] > max || (i + 1 < count ? *end != ' ' : *end != '\0'))
			return false;
		text = end + (i + 1 < count);
	}
	return true;
}

static bool get_numbers(const ConfigSection *section, const char *key, long *values, unsigned int count, long min, long max)
{
	const char *text;
	return config_get_string_option(section, key, &text) && parse_numbers(text, values, count, min, max);
}

static bool get_byte(const ConfigSection *section, const char *key, Uint8 *out)
{
	long value;
	if (!get_numbers(section, key, &value, 1, 0, 255))
		return false;
	*out = value;
	return true;
}

static bool get_text(const ConfigSection *section, const char *key, char *out, size_t size)
{
	const char *text;
	if (!config_get_string_option(section, key, &text) || strlen(text) >= size)
		return false;
	strcpy(out, text);
	return true;
}

static void set_numbers(ConfigSection *section, const char *key, const long *values, unsigned int count)
{
	char text[64];
	int used = 0;
	for (unsigned int i = 0; i < count; ++i)
		used += snprintf(text + used, sizeof(text) - used, i ? " %ld" : "%ld", values[i]);
	config_set_string_option(section, key, text);
}

static void set_number(ConfigSection *section, const char *key, long value)
{
	set_numbers(section, key, &value, 1);
}

// A row's section name: "<page> <row>", the row 1-10 or "latest".
static bool parse_row_name(const char *name, unsigned int *page, unsigned int *row)
{
	for (*page = 0; *page < PAGE_COUNT; ++*page)
	{
		const size_t length = strlen(page_names[*page]);
		if (strncmp(name, page_names[*page], length) || name[length] != ' ')
			continue;
		const char *index = name + length + 1;
		if (!strcmp(index, "latest"))
		{
			*row = ROW_LATEST;
			return true;
		}
		long value;
		if (!parse_numbers(index, &value, 1, 1, SAVE_ROWS) || index[0] == '0')
			return false;
		*row = value - 1;
		return true;
	}
	return false;
}

// Each remembered entry of the sidekicks key: a two-player series below optionSelect's end at level 101 to 103, or 0 0
// for none; other modes' left and right sidekicks
static bool sidekicks_valid(Uint8 mode, const long *values)
{
	for (unsigned int i = 0; i < COUNTOF(((SaveGame *)NULL)->sidekicks); ++i)
	{
		const long a = values[2 * i], b = values[2 * i + 1];
		if (mode == GAME_TWO_PLAYER ? (a != 0 || b != 0) && (a < 1 || a >= (long)COUNTOF(optionSelect) || b < 101 || b > 103)
		                            : a > OPTION_NUM || b > OPTION_NUM)
			return false;
	}
	return true;
}

static bool parse_game(const ConfigSection *section, SaveGame *game)
{
	memset(game, 0, sizeof(*game));
	const char *mode;
	if (!config_get_string_option(section, "mode", &mode))
		return false;
	for (game->mode = 0; game->mode < GAME_MODE_COUNT && strcmp(mode, mode_names[game->mode]); ++game->mode)
		;
	long level, pair[2];
	if (!get_numbers(section, "level", &level, 1, 1, 255))
		return false;
	game->level = level;
	if (!get_byte(section, "episode", &game->episode) || !get_byte(section, "initial episode", &game->initial_episode) ||
	    !get_text(section, "level name", game->level_name, sizeof(game->level_name)) ||
	    !get_byte(section, "difficulty", &game->difficulty) ||
	    !get_byte(section, "initial difficulty", &game->initial_difficulty) ||
	    !get_byte(section, "secret hint", &game->secret_hint) || !get_byte(section, "cubes", &game->cubes) ||
	    !config_get_bool_option(section, "game has repeated", &game->game_has_repeated))
		return false;
	// Optional keys keep their defaults when absent or malformed: no finished levels, no lives, no weapons, no sidekicks.
	get_byte(section, "levels finished", &game->levels_finished);
	if (get_numbers(section, "lives", pair, 2, 1, ARCADE_LIVES_MAX))
		game->lives[0] = pair[0], game->lives[1] = pair[1];
	// Every row has a name; the latest rows' is LAST LEVEL.
	if (!get_text(section, "name", game->name, sizeof(game->name)))
		return false;
	if (!get_numbers(section, "input", pair, 2, 0, 255))
		return false;
	game->input[0] = pair[0], game->input[1] = pair[1];
	if (!get_numbers(section, "power", pair, 2, 0, 255))
		return false;
	game->power[0] = pair[0], game->power[1] = pair[1];
	if (!get_numbers(section, "cash", pair, 2, INT32_MIN, INT32_MAX))
		return false;
	game->cash[0] = pair[0], game->cash[1] = pair[1];
	long weapons[COUNTOF(game->weapons[0])];
	for (unsigned int port = 0; port < COUNTOF(game->weapons); ++port)
		if (get_numbers(section, weapon_keys[port], weapons, COUNTOF(weapons), 0, PORT_NUM))
			for (unsigned int i = 0; i < COUNTOF(weapons); ++i)
				game->weapons[port][i] = weapons[i];
	long sidekicks[COUNTOF(game->sidekicks) * 2];
	if (get_numbers(section, sidekicks_key, sidekicks, COUNTOF(sidekicks), 0, 255) && sidekicks_valid(game->mode, sidekicks))
		for (unsigned int i = 0; i < COUNTOF(sidekicks); ++i)
			game->sidekicks[i / 2][i % 2] = sidekicks[i];
	for (unsigned int p = 0; p < COUNTOF(game->items); ++p)
		for (unsigned int i = 0; i < COUNTOF(item_fields); ++i)
		{
			char key[32];
			snprintf(key, sizeof(key), "p%u %s", p + 1, item_fields[i].key);
			if (!get_byte(section, key, (Uint8 *)&game->items[p] + item_fields[i].offset))
				return false;
		}
	return save_valid(game);
}

// A score entry: "<score> <difficulty> <name>", the name to the end.
static bool parse_score(const char *text, T2KHighScoreType *score)
{
	char *end;
	errno = 0;
	const long value = strtol(text, &end, 10);
	if (end == text || errno || value < INT32_MIN || value > INT32_MAX || *end != ' ')
		return false;
	text = end + 1;
	const unsigned long difficulty = strtoul(text, &end, 10);
	if (end == text || *text == '-' || difficulty > 255 || *end != ' ' || strlen(end + 1) >= sizeof(score->playerName))
		return false;
	score->score = value;
	score->difficulty = difficulty;
	strcpy(score->playerName, end + 1);
	return true;
}

static bool saves_parse(FILE *file, SaveFile *out)
{
	// The parser skips lines it cannot read, so validation decides.
	Config config;
	config_parse(&config, file);
	ConfigSection *section = config_find_section(&config, "saves", NULL);
	long version;
	bool ok = section && get_numbers(section, "version", &version, 1, 0, LONG_MAX) && version == SAVES_VERSION;
	memset(out, 0, sizeof(*out));
	bool rows[PAGE_COUNT][SAVE_ROWS + 1] = {{false}};
	for (unsigned int s = 0; ok && s < config.sections_count; ++s)
	{
		section = &config.sections[s];
		if (strcmp(config_string_to_cstr(&section->type), "game"))
			continue;
		unsigned int page, row;
		const char *name = config_string_to_cstr(&section->name);
		ok = name && parse_row_name(name, &page, &row) && !rows[page][row] && parse_game(section, &out->rows[page][row]);
		if (ok)
			rows[page][row] = true;
	}
	for (unsigned int table = 0; ok && table < COUNTOF(out->scores); ++table)
	{
		char name[8];
		snprintf(name, sizeof(name), "%u", table);
		section = config_find_section(&config, "scores", name);
		ConfigOption *entries = section ? config_get_option(section, "entry") : NULL;
		ok = entries && config_get_value_count(entries) == COUNTOF(out->scores[0]);
		for (unsigned int i = 0; ok && i < COUNTOF(out->scores[0]); ++i)
			ok = parse_score(config_string_to_cstr(&entries->v.values[i]), &out->scores[table][i]);
	}
	config_deinit(&config);
	return ok;
}

static void saves_format(FILE *file, const SaveFile *in)
{
	Config config;
	config_init(&config);
	ConfigSection *section = config_add_section(&config, "saves", NULL);
	if (!section)
		exit(EXIT_FAILURE);  // out of memory
	set_number(section, "version", SAVES_VERSION);
	for (unsigned int page = 0; page < PAGE_COUNT; ++page)
		for (unsigned int row = 0; row <= SAVE_ROWS; ++row)
		{
			const SaveGame *game = &in->rows[page][row];
			if (!game->level)
				continue;
			char name[32];
			if (row == ROW_LATEST)
				snprintf(name, sizeof(name), "%s latest", page_names[page]);
			else
				snprintf(name, sizeof(name), "%s %u", page_names[page], row + 1);
			if (!(section = config_add_section(&config, "game", name)))
				exit(EXIT_FAILURE);  // out of memory
			config_set_string_option(section, "mode", mode_names[game->mode]);
			set_number(section, "level", game->level);
			set_number(section, "episode", game->episode);
			set_number(section, "initial episode", game->initial_episode);
			config_set_string_option(section, "level name", game->level_name);
			config_set_string_option(section, "name", game->name);
			set_number(section, "difficulty", game->difficulty);
			set_number(section, "initial difficulty", game->initial_difficulty);
			config_set_bool_option(section, "game has repeated", game->game_has_repeated, NO_YES);
			set_number(section, "secret hint", game->secret_hint);
			set_number(section, "cubes", game->cubes);
			if (game->levels_finished)
				set_number(section, "levels finished", game->levels_finished);
			if (game->lives[0])
				set_numbers(section, "lives", (const long[]){ game->lives[0], game->lives[1] }, 2);
			set_numbers(section, "input", (const long[]){ game->input[0], game->input[1] }, 2);
			set_numbers(section, "power", (const long[]){ game->power[0], game->power[1] }, 2);
			set_numbers(section, "cash", (const long[]){ game->cash[0], game->cash[1] }, 2);
			for (unsigned int port = 0; port < COUNTOF(game->weapons); ++port)
				if (game->weapons[port][0])
					set_numbers(section, weapon_keys[port], (const long[]){ game->weapons[port][0], game->weapons[port][1],
					                                                        game->weapons[port][2] }, 3);
			if (game->sidekicks[0][0] || game->sidekicks[0][1])
			{
				long sidekicks[COUNTOF(game->sidekicks) * 2];
				for (unsigned int i = 0; i < COUNTOF(sidekicks); ++i)
					sidekicks[i] = game->sidekicks[i / 2][i % 2];
				set_numbers(section, sidekicks_key, sidekicks, COUNTOF(sidekicks));
			}
			for (unsigned int p = 0; p < COUNTOF(game->items); ++p)
				for (unsigned int i = 0; i < COUNTOF(item_fields); ++i)
				{
					char key[32];
					snprintf(key, sizeof(key), "p%u %s", p + 1, item_fields[i].key);
					set_number(section, key, *((const Uint8 *)&game->items[p] + item_fields[i].offset));
				}
		}
	for (unsigned int table = 0; table < COUNTOF(in->scores); ++table)
	{
		char name[8];
		snprintf(name, sizeof(name), "%u", table);
		ConfigOption *entries = (section = config_add_section(&config, "scores", name)) ?
		                        config_set_option(section, "entry", NULL) : NULL;
		if (!entries)
			exit(EXIT_FAILURE);  // out of memory
		for (unsigned int i = 0; i < COUNTOF(in->scores[0]); ++i)
		{
			const T2KHighScoreType *score = &in->scores[table][i];
			char text[64];
			snprintf(text, sizeof(text), "%d %u %s", (int)score->score, (unsigned int)score->difficulty, score->playerName);
			if (!config_add_value(entries, text))
				exit(EXIT_FAILURE);  // out of memory
		}
	}
	config_write(&config, file);
	config_deinit(&config);
}

// What a first run without saves gets: no games and the Tyrian 2000 default scores. The original also drew scores for
// its 22 slots that nothing shows; those draws stay, so the RNG continues as it always has.
static void saves_defaults(void)
{
	memset(&saves, 0, sizeof(saves));
	for (int slot = 0; slot < 22; ++slot)
	{
		mt_rand();
		mt_rand();
		if (slot % 6 > 2)
			mt_rand();
	}
	for (int table = 0; table < 10; ++table)
		for (int i = 0; i < 3; ++i)
		{
			// Timed battle scores
			saves.scores[table][i].score = ((mt_rand() % 50) + 1) * 100;
			strlcpy(saves.scores[table][i].playerName, defaultHighScoreNames[mt_rand() % COUNTOF(defaultHighScoreNames)], sizeof(saves.scores[table][i].playerName));
		}
	for (int table = 10; table < 20; ++table)
		for (int i = 0; i < 3; ++i)
		{
			// Episode scores; odd tables are the two-player boards
			saves.scores[table][i].score = ((mt_rand() % 20) + 1) * 1000;
			if (table & 1)
				strlcpy(saves.scores[table][i].playerName, defaultTeamNames[mt_rand() % COUNTOF(defaultTeamNames)], sizeof(saves.scores[table][i].playerName));
			else
				strlcpy(saves.scores[table][i].playerName, defaultHighScoreNames[mt_rand() % COUNTOF(defaultHighScoreNames)], sizeof(saves.scores[table][i].playerName));
		}
}

static void user_path(char *path, size_t size, const char *file)
{
	snprintf(path, size, "%s/%s", get_user_directory(), file);
}

void saves_read(void)
{
	FILE *file = dir_fopen(get_user_directory(), "saves.cfg", "r");
	if (file)
	{
		const bool ok = saves_parse(file, &saves);
		efclose(file);
		if (ok)
			return;
		// Kept for recovery; the game goes on with the next source.
		char path[1024], bad[1024];
		user_path(path, sizeof(path), "saves.cfg");
		user_path(bad, sizeof(bad), "saves.cfg.bad");
		remove(bad);
		if (rename(path, bad) != 0)
			_fprintf(stderr, "warning: cannot rename the unreadable saves.cfg: %s\n", strerror(errno));
		else
			_fprintf(stderr, "warning: saves.cfg is unreadable; it is kept as saves.cfg.bad\n");
	}
	if (save_import(get_user_directory(), &saves))
		return;
	saves_defaults();
}

bool saves_write(void)
{
#if defined(TARGET_WIN32) && !defined(__DJGPP__)
	mkdir(get_user_directory());
#else
	mkdir(get_user_directory(), 0700);
#endif
	char path[1024], temporary[1024];
	user_path(path, sizeof(path), "saves.cfg");
	user_path(temporary, sizeof(temporary), "saves.cfg.new");
	FILE *file = fopen(temporary, "w");
	if (!file)
	{
		_fprintf(stderr, "warning: cannot write saves.cfg.new: %s\n", strerror(errno));
		return false;
	}
	saves_format(file, &saves);
	// The previous saves.cfg stays until the new one is complete on disk.
	bool ok = fflush(file) == 0 && !ferror(file);
#if _POSIX_C_SOURCE >= 1 || _XOPEN_SOURCE || _POSIX_SOURCE
	ok = ok && fsync(fileno(file)) == 0;
#endif
	ok = fclose(file) == 0 && ok;
	if (ok && rename(temporary, path) != 0)
	{
		// Windows does not rename over an existing file.
		remove(path);
		ok = rename(temporary, path) == 0;
	}
	if (!ok)
	{
		_fprintf(stderr, "warning: cannot write saves.cfg: %s\n", strerror(errno));
		remove(temporary);
	}
	return ok;
}
