/*
 * OpenTyrian: A modern cross-platform port of Tyrian
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the
 * GNU General Public License as published by the Free Software Foundation; either version 2 of the
 * License, or (at your option) any later version.
 */
// Reads tyrian.sav as the original Tyrian 2000 / OpenTyrian2000 wrote it (22 slots) and as v1.0 did (with the
// 1 Player Arcade page, slots 23-33). The file is only read.
#include "save.h"

#include "file.h"
#include "opentyr.h"
#include "varz.h"

#include <stdio.h>
#include <string.h>

enum
{
	RECORD_SIZE = 109,
	ORIGINAL_SLOTS = 22,
	SHIP_EDIT_SIZE = 100,                                   // ship-edit flags and the editor level, never read
	PLAIN_SIZE = ORIGINAL_SLOTS * RECORD_SIZE + SHIP_EDIT_SIZE,
	ENCRYPTED_SIZE = PLAIN_SIZE + 4,                        // and four checksums
	SLOTS = PAGE_COUNT * (SAVE_ROWS + 1),                   // 1-11 the full game page, 12-22 two players, 23-33 arcade
	ARCADE_PAGE_SIZE = 8 + (SLOTS - ORIGINAL_SLOTS) * RECORD_SIZE,
};

static const Uint8 crypt_key[10] = { 15, 50, 89, 240, 147, 34, 86, 9, 32, 208 };
static const char arcade_page_magic[8] = { 'O', 'T', '2', '0', '4', '6', 'A', '1' };

static Uint16 le16(const Uint8 *p) { return p[0] | p[1] << 8; }
static Sint32 le32(const Uint8 *p) { return (Sint32)((Uint32)p[0] | (Uint32)p[1] << 8 | (Uint32)p[2] << 16 | (Uint32)p[3] << 24); }

// The checksums cover the plain bytes; the XOR chain runs over them under the ten-byte key.
static bool decrypt(const Uint8 *encrypted, Uint8 *plain)
{
	for (int x = PLAIN_SIZE - 1; x >= 0; --x)
		plain[x] = encrypted[x] ^ crypt_key[(x + 1) % 10] ^ (x > 0 ? encrypted[x - 1] : 0);
	Uint8 add = 0, sub = 0, mul = 1, xor = 0;
	for (int x = 0; x < PLAIN_SIZE; ++x)
	{
		add += plain[x];
		sub -= plain[x];
		mul = mul * plain[x] + 1;
		xor ^= plain[x];
	}
	const Uint8 *stored = encrypted + PLAIN_SIZE;
	return stored[0] == add && stored[1] == sub && stored[2] == mul && stored[3] == xor;
}

// JE_PItemsType order: front, rear, super_arcade_mode, sidekicks, generator, sidekick level and series, initial episode,
// shield, special, ship.
static void decode_items(const Uint8 *p, SaveItems *items)
{
	*items = (SaveItems){ .front = p[0], .rear = p[1], .super_arcade_mode = p[2], .sidekick = { p[3], p[4] },
	                      .generator = p[5], .sidekick_level = p[6], .sidekick_series = p[7], .shield = p[9],
	                      .special = p[10], .ship = p[11] };
}

static void copy_text(char *out, size_t size, const Uint8 *text, size_t length)
{
	length = SDL_min(length, size - 1);
	memcpy(out, text, length);
	out[length] = '\0';
}

// The mode v1.0 loads a slot as: its page, and on the full game page items[0].super_arcade_mode.
static GameMode slot_mode(unsigned int slot, Uint8 super_arcade_mode)
{
	if (slot > SAVE_ROWS + 1)
		return slot > 2 * (SAVE_ROWS + 1) ? GAME_ARCADE : GAME_TWO_PLAYER;
	if (super_arcade_mode == SA_NONE)
		return GAME_FULL;
	if (super_arcade_mode <= SA_LASTSHIP)
		return GAME_SUPER_ARCADE;
	return super_arcade_mode == SA_SUPERTYRIAN ? GAME_SUPER_TYRIAN : GAME_ARCADE;
}

static void decode_record(unsigned int slot, const Uint8 *p, SaveGame *game)
{
	memset(game, 0, sizeof(*game));
	game->level = le16(p + 2);
	if (!game->level) return;
	decode_items(p + 4, &game->items[0]);
	game->initial_episode = p[12];
	game->cash[0] = le32(p + 16);
	game->cash[1] = le32(p + 20);
	copy_text(game->level_name, sizeof(game->level_name), p + 25, p[24]);
	copy_text(game->name, sizeof(game->name), p + 34, 14);
	game->cubes = p[48];
	game->power[0] = p[49];
	game->power[1] = p[50];
	game->episode = p[51];
	decode_items(p + 52, &game->items[1]);
	game->difficulty = p[64];
	game->secret_hint = p[65];
	game->input[0] = p[66];
	game->input[1] = p[67];
	// Games saved with the old keyboard-and-mouse default take the two joysticks.
	if (game->input[0] == 1 && game->input[1] == 2)
	{
		game->input[0] = 3;
		game->input[1] = 4;
	}
	game->game_has_repeated = p[68] != 0;
	game->initial_difficulty = p[69];
	game->mode = slot_mode(slot, game->items[0].super_arcade_mode);
}

static void import_record(unsigned int slot, const Uint8 *p, SaveFile *out)
{
	SaveGame game;
	decode_record(slot, p, &game);
	if (game.level && !save_valid(&game))
	{
		_fprintf(stderr, "warning: tyrian.sav slot %u is out of range; it is not imported\n", slot);
		return;
	}
	SaveGame *row = &out->rows[(slot - 1) / (SAVE_ROWS + 1)][(slot - 1) % (SAVE_ROWS + 1)];
	*row = game;
}

bool save_import(const char *directory, SaveFile *out)
{
	FILE *file = dir_fopen(directory, "tyrian.sav", "rb");
	if (!file)
		return false;
	static Uint8 encrypted[ENCRYPTED_SIZE], plain[PLAIN_SIZE];
	SaveFile imported = {0};
	bool ok = fread(encrypted, 1, sizeof(encrypted), file) == sizeof(encrypted) && decrypt(encrypted, plain);
	for (unsigned int slot = 1; ok && slot <= ORIGINAL_SLOTS; ++slot)
		import_record(slot, plain + (slot - 1) * RECORD_SIZE, &imported);
	// Unencrypted Tyrian 2000 scores follow: tables 10-19 carry an unread word after each score.
	for (unsigned int table = 0; ok && table < COUNTOF(imported.scores); ++table)
		for (unsigned int i = 0; ok && i < COUNTOF(imported.scores[0]); ++i)
		{
			Uint8 entry[39];
			const size_t size = table < 10 ? 35 : 39, name = size - 31;
			if (fread(entry, 1, size, file) != size)
			{
				ok = false;
				break;
			}
			T2KHighScoreType *score = &imported.scores[table][i];
			score->score = le32(entry);
			copy_text(score->playerName, sizeof(score->playerName), entry + name + 1, SDL_min(entry[name], 29));
			score->difficulty = entry[name + 30];
		}
	static Uint8 page[ARCADE_PAGE_SIZE];
	if (ok && fread(page, 1, sizeof(page), file) == sizeof(page) && !memcmp(page, arcade_page_magic, sizeof(arcade_page_magic)))
		for (unsigned int slot = ORIGINAL_SLOTS + 1; slot <= SLOTS; ++slot)
			import_record(slot, page + sizeof(arcade_page_magic) + (slot - ORIGINAL_SLOTS - 1) * RECORD_SIZE, &imported);
	efclose(file);
	if (!ok)
	{
		_fprintf(stderr, "warning: tyrian.sav is truncated or fails its checksums; it is not imported\n");
		return false;
	}
	// Slot 11, the full game's latest save, can hold an arcade-mode game in both layouts. It moves to the arcade latest
	// row if that is empty, else to the full game page's first free manual row.
	SaveGame *latest = &imported.rows[PAGE_FULL][ROW_LATEST];
	if (latest->level && latest->mode != GAME_FULL)
	{
		SaveGame *to = imported.rows[PAGE_ARCADE][ROW_LATEST].level ? NULL : &imported.rows[PAGE_ARCADE][ROW_LATEST];
		for (unsigned int row = 0; !to && row < SAVE_ROWS; ++row)
			if (!imported.rows[PAGE_FULL][row].level)
				to = &imported.rows[PAGE_FULL][row];
		if (to)
		{
			*to = *latest;
			memset(latest, 0, sizeof(*latest));
		}
	}
	*out = imported;
	return true;
}
