/*
 * OpenTyrian: A modern cross-platform port of Tyrian
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the
 * GNU General Public License as published by the Free Software Foundation; either version 2 of the
 * License, or (at your option) any later version.
 */
#ifndef SAVE_H
#define SAVE_H

#include "opentyr.h"

#include <stdbool.h>
#include <stdio.h>

// Saved games and the Tyrian 2000 high scores, kept in saves.cfg in the user directory.

typedef enum { GAME_FULL, GAME_ARCADE, GAME_TWO_PLAYER, GAME_SUPER_ARCADE, GAME_SUPER_TYRIAN, GAME_TIMED, GAME_MODE_COUNT } GameMode;
typedef enum { PAGE_FULL, PAGE_TWO_PLAYER, PAGE_ARCADE, PAGE_COUNT } SavePage;  // the Load Game page order
enum { SAVE_ROWS = 10, ROW_LATEST = SAVE_ROWS };                                // rows 0-9 manual, row 10 latest
enum { SAVE_SLOTS = PAGE_COUNT * (SAVE_ROWS + 1) };                             // slots 1-33 number the rows page by page

typedef struct  // PlayerItems without weapon power, which SaveGame.power holds
{
	Uint8 front, rear, super_arcade_mode, sidekick[2], generator, sidekick_level, sidekick_series, shield, special, ship;
} SaveItems;

typedef struct
{
	Uint8 mode;                 // GameMode
	Uint16 level;               // mainLevel to start at; 0 marks an empty row
	Uint8 episode, initial_episode;
	char level_name[11];        // "Completed" after an episode's last level
	char name[15];
	SaveItems items[2];         // player 1; player 2 in two-player games, else player 1's last items
	Sint32 cash[2];
	Uint8 power[2];             // player 1's front and player 2's rear in two-player games, else player 1's
	Uint8 cubes, difficulty, initial_difficulty, secret_hint, input[2];
	bool game_has_repeated;
} SaveGame;

typedef struct
{
	JE_longint score;
	char playerName[30];
	JE_byte difficulty;
} T2KHighScoreType;

typedef struct
{
	SaveGame rows[PAGE_COUNT][SAVE_ROWS + 1];
	T2KHighScoreType scores[20][3];  // tables 0-9 timed battle, 10-19 the episodes' one- and two-player boards
} SaveFile;

extern SaveFile saves;
// The score screens address the tables by their v1.0 name.
#define t2kHighScores (saves.scores)

// The row behind a v1.0 slot number: 1-11 the full game page, 12-22 two players, 23-33 arcade.
SaveGame *save_slot(unsigned int slot);
// The mode a slot's game loads as: its page, and on the full game page items[0].super_arcade_mode.
GameMode save_slot_mode(unsigned int slot, Uint8 super_arcade_mode);
bool save_valid(const SaveGame *game);

void saves_read(void);   // saves.cfg, else tyrian.sav once, else first-run defaults; a bad saves.cfg becomes saves.cfg.bad
bool saves_write(void);  // saves.cfg, replaced atomically
// tyrian.sav from the original or v1.0 into out; false if it is missing or fails its checksums.
bool save_import(const char *directory, SaveFile *out);

void JE_saveGame(JE_byte slot, const char *name);
/* The slot holding the latest save of the game being played: 22 for two players; 33 for a one-player arcade game that
 * is not timed, Galaga or Super Arcade, which includes Super Tyrian; else 11. */
JE_byte latest_save_slot(void);
void JE_loadGame(JE_byte slot);

#endif
