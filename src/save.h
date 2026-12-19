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
// The latest row as the save screens show it, underlined, whatever name it was written with (LAST LEVEL).
#define AUTOSAVE_LABEL "[AUTOSAVE]"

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
	Uint8 levels_finished;      // normal levels finished in the episode, for progress difficulty
	Uint8 lives[2];             // arcade_lives under arcade_lives_rules(); the key is optional, absent (0) otherwise
	Uint8 weapons[2][3];        // gun_weapons; the keys are optional, absent when a gun remembers none
	// sidekick_memory: player 1's left and right sidekicks, or player 2's series and level in two-player games, per
	// entry; the key is optional, absent when no sidekicks are remembered
	Uint8 sidekicks[3][2];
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

// A game has one mode, fixed when it starts, and its saves go to that mode's page; flags the episode script changes
// later don't move them.
extern GameMode game_mode;            // set at the top of JE_main, and by save_load
GameMode game_mode_from_flags(void);
SavePage save_page(GameMode mode);    // Super Arcade and Super Tyrian share the arcade page
const SaveGame *save_row(SavePage page, unsigned int row);  // NULL when the row is empty
void save_store(unsigned int row, const char *name);        // the game's page; a manual row also refreshes the latest row
void save_checkpoint(void);           // level start and the 'b' savepoint: the latest row; nothing in a timed battle
void save_load(SavePage page, unsigned int row);           // the game, its flags from the saved mode
void save_delete(SavePage page, unsigned int row);         // empties a manual row and writes the file
bool save_valid(const SaveGame *game);

void saves_read(void);   // saves.cfg, else tyrian.sav once, else first-run defaults; a bad saves.cfg becomes saves.cfg.bad
bool saves_write(void);  // saves.cfg, replaced atomically
// tyrian.sav from the original or v1.0 into out; false if it is missing or fails its checksums.
bool save_import(const char *directory, SaveFile *out);

#endif
