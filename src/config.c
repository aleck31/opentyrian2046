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
#include "config.h"

#include "episodes.h"
#include "file.h"
#include "hd_assets.h"
#include "joystick.h"
#include "i18n.h"
#include "loudness.h"
#include "mtrand.h"
#include "nortsong.h"
#include "opentyr.h"
#include "player.h"
#include "varz.h"
#include "vga256d.h"
#include "video.h"
#include "wide_polish.h"

#include <stdio.h>
#include <sys/stat.h>

#if defined(_MSC_VER)
#include <direct.h>

#undef  mkdir
#define mkdir _mkdir
#else
#include <unistd.h>
#endif

#ifdef PSP
#include <pspiofilemgr.h>
#endif

#ifdef VITA
#include <psp2/io/stat.h>
#endif

#if defined(__APPLE__) & defined(__MACH__)
#include "macos-bundle.h"
#endif

#ifdef WITH_SDL3_ESP
#define CONFIG_LITTLEFS 1
#endif

/* Configuration Load/Save handler */

const DosKeySettings defaultDosKeySettings =
{
	72, 80, 75, 77, 57, 28, 29, 56
};

const MouseSettings defaultMouseSettings =
{
	1, 4, 5
};

const KeySettings defaultKeySettings =
{
	SDL_SCANCODE_UP,
	SDL_SCANCODE_DOWN,
	SDL_SCANCODE_LEFT,
	SDL_SCANCODE_RIGHT,
#ifdef APPLETV
    SDL_SCANCODE_RETURN,
    SDL_SCANCODE_SPACE,
#else
	SDL_SCANCODE_SPACE,
	SDL_SCANCODE_RETURN,
#endif
	SDL_SCANCODE_LCTRL,
	SDL_SCANCODE_LALT,
};

static const char *const keySettingNames[] =
{
	"up",
	"down",
	"left",
	"right",
	"fire",
	"change fire",
	"left sidekick",
	"right sidekick",
};

static const char *const mouseSettingNames[] =
{
	"left mouse",
	"right mouse",
	"middle mouse",
};

static const char *const mouseSettingValues[] =
{
	"fire main weapon",
	"fire left sidekick",
	"fire right sidekick",
	"fire both sidekicks",
	"change rear mode",
};

EXTATTR char defaultHighScoreNames[39][23]; /* [1..39] of string [22] */
EXTATTR char defaultTeamNames[10][25]; /* [1..22] of string [24] */

JE_boolean smoothies[9] = /* [1..9] */
{ 0, 0, 0, 0, 0, 0, 0, 0, 0 };

JE_byte starShowVGASpecialCode;

/* CubeData */
JE_word lastCubeMax, cubeMax;
JE_word cubeList[4]; /* [1..4] */

/* High-Score Stuff */
JE_boolean gameHasRepeated;  // can only get highscore on first play-through

/* Difficulty */
JE_shortint difficultyLevel, oldDifficultyLevel,
            initialDifficulty;  // can only get highscore on initial episode

/* Timed Battle */
JE_byte timeBattleSelection;

/* Player Stuff */
uint    power, lastPower, powerAdd;
JE_byte shieldWait, shieldT;

JE_byte          shotRepeat[11], shotMultiPos[11];
JE_boolean       portConfigChange, portConfigDone;

/* Level Data */
char    lastLevelName[11], levelName[11]; /* string [10] */
JE_byte mainLevel, nextLevel, saveLevel;   /*Current Level #*/

/* Keyboard Junk */
DosKeySettings dosKeySettings;
KeySettings keySettings;

/* Mouse settings */
MouseSettings mouseSettings;

/* Configuration */
JE_shortint levelFilter, levelFilterNew, levelBrightness, levelBrightnessChg;
JE_boolean  filtrationAvail, filterActive, filterFade, filterFadeStart;

JE_boolean gameJustLoaded;

JE_boolean galagaMode;

JE_boolean extraGame;

JE_boolean twoPlayerMode, twoPlayerLinked, onePlayerAction, timedBattleMode, superTyrian;
JE_boolean trentWin = false;
JE_byte    superArcadeMode;

JE_byte    superArcadePowerUp;

JE_real linkGunDirec;
JE_byte inputDevice[2] = { 3, 4 }; // 0:any  1:keyboard  2:mouse  3+:joystick

JE_byte secretHint;
JE_byte background3over;
JE_byte background2over;
JE_byte gammaCorrection;
JE_boolean superPause = false;
JE_boolean explosionTransparent,
           youAreCheating,
           displayScore,
           background2, smoothScroll, wild, superWild, starActive,
           topEnemyOver,
           skyEnemyOverAll,
           background2notTransparent;

JE_byte soundEffects; // dummy value for config
JE_byte versionNum;   /* SW 1.0 and SW/Reg 1.1 = 0 or 1
                       * EA 1.2 = 2        T2K = 3*/

JE_byte    fastPlay;
JE_boolean pentiumMode;

/* Savegame files */
JE_byte    gameSpeed;
JE_byte    processorType;  /* 1=386 2=486 3=Pentium Hyper */

Config opentyrian_config;  // implicitly initialized

#ifdef WITH_SDL1
SDL_Scancode SDL_GetScancodeFromName(const char *name)
{
    int i;

    if (!name || !*name) {
        return SDL_SCANCODE_UNKNOWN;
    }

    i = atoi(name);

    return (SDL_Scancode)i;
}

char name[32];

#ifndef __NDS__
const char *SDL_GetScancodeName(SDL_Scancode scancode)
{
    if (((int)scancode) < SDL_SCANCODE_UNKNOWN || scancode >= SDL_NUM_SCANCODES) {
        return "";
    }

    snprintf(name, sizeof(name), "%d", (int)scancode);

    const char *nameptr = (const char *)name;

    if (nameptr[0]) {
        return (const char *)nameptr;
    }

    return "";
}
#endif
#endif

bool load_opentyrian_config(void)
{
	// defaults
	i18n_chinese = false;
	fullscreen_display = -1;
	memcpy(keySettings, defaultKeySettings, sizeof(keySettings));
	memcpy(mouseSettings, defaultMouseSettings, sizeof(mouseSettings));
	
	Config *config = &opentyrian_config;
	FILE *file = dir_fopen_warn(get_user_directory(), "opentyrian.cfg", "r");

	if (file == NULL)
		return false;

	if (!config_parse(config, file))
	{
		efclose(file);
		
		return false;
	}
	
	ConfigSection *section;
	
	section = config_find_section(config, "video", NULL);
	if (section != NULL)
	{
		// Old files may still hold a "scaler" item; nothing reads it.
		config_get_int_option(section, "fullscreen", &fullscreen_display);

		const char *art;
		if (config_get_string_option(section, "art", &art))
			hd_art_enabled = strcmp(art, "classic") != 0;
		const char *haze;
		if (config_get_string_option(section, "haze", &haze))
			haze_setting = strcmp(haze, "off") != 0;
	}

	section = config_find_section(config, "language", NULL);
	if (section != NULL)
	{
		const char *language;
		if (config_get_string_option(section, "story", &language))
			i18n_chinese = strcmp(language, "zh") == 0;
	}

	section = config_find_section(config, "keyboard", NULL);
	if (section != NULL)
	{
		for (size_t i = 0; i < COUNTOF(keySettings); ++i)
		{
			const char *keyName;
			if (config_get_string_option(section, keySettingNames[i], &keyName))
			{
				SDL_Scancode scancode = SDL_GetScancodeFromName(keyName);
				if (scancode != SDL_SCANCODE_UNKNOWN)
					keySettings[i] = scancode;
			}
		}
	}

	section = config_find_section(config, "mouse", NULL);
	if (section != NULL)
	{
		for (size_t i = 0; i < COUNTOF(mouseSettings); ++i)
		{
			const char *mouseValue;
			if (config_get_string_option(section, mouseSettingNames[i], &mouseValue))
			{
				for (size_t val = 1; val <= COUNTOF(mouseSettingValues); ++val)
				{
					if (strcmp(mouseValue, mouseSettingValues[val - 1]))
						continue;

					mouseSettings[i] = val;
					break;
				}
			}
		}
	}
	section = config_find_section(config, "music", NULL);
	if (section != NULL)
	{
		const char *music_device_name;
		const char *soundfont_name;

		if (config_get_string_option(section, "music_device", &music_device_name))
		{
			for (size_t i = 0; i < COUNTOF(music_device_names); ++i)
			{
				if (strcmp(music_device_name, music_device_names[i]) == 0)
				{
					music_device = (MusicDevice)i;
					break;
				}
			}
		}

		if (config_get_string_option(section, "soundfont", &soundfont_name))
			strlcpy(soundfont, soundfont_name, MAX(strlen(soundfont_name) + 1, 4096));
		
		
	}

	efclose(file);

	return true;
}

bool save_opentyrian_config(void)
{
	Config *config = &opentyrian_config;
	
	ConfigSection *section;
	
	section = config_find_or_add_section(config, "video", NULL);
	if (section == NULL)
		exit(EXIT_FAILURE);  // out of memory
	
	config_set_int_option(section, "fullscreen", fullscreen_display);

	config_set_string_option(section, "art", hd_art_enabled ? "hd" : "classic");
	config_set_string_option(section, "haze", haze_setting ? "on" : "off");

	section = config_find_or_add_section(config, "language", NULL);
	if (section == NULL) exit(EXIT_FAILURE);
	config_set_string_option(section, "story", i18n_chinese ? "zh" : "en");

	section = config_find_or_add_section(config, "keyboard", NULL);
	if (section == NULL)
		exit(EXIT_FAILURE);  // out of memory

	for (size_t i = 0; i < COUNTOF(keySettings); ++i)
	{
		const char *keyName = SDL_GetScancodeName(keySettings[i]);
		if (keyName[0] == '\0')
			keyName = NULL;
		config_set_string_option(section, keySettingNames[i], keyName);
	}

#if defined(VITA) || defined(PSP)
    sceIoMkdir(get_user_directory(), 0777);
#else
#if defined(TARGET_WIN32) && !defined(__DJGPP__)
	mkdir(get_user_directory());
#else
	mkdir(get_user_directory(), 0700);
#endif
#endif

	// Tyrian 2000 doesn't save mouse settings, so we do it ourselves
	section = config_find_or_add_section(config, "mouse", NULL);
	if (section == NULL)
		exit(EXIT_FAILURE);  // out of memory
	
	for (size_t i = 0; i < COUNTOF(mouseSettings); ++i)
		config_set_string_option(section, mouseSettingNames[i], mouseSettingValues[mouseSettings[i] - 1]);

	section = config_find_or_add_section(config, "music", NULL);
	if (section == NULL)
		exit(EXIT_FAILURE);  // out of memory

	config_set_string_option(section, "music_device", music_device_names[music_device]);
	config_set_string_option(section, "soundfont", soundfont);

	FILE *file = dir_fopen(get_user_directory(), "opentyrian.cfg", "w");
	if (file == NULL)
		return false;

	config_write(config, file);
	
#if _POSIX_C_SOURCE >= 1 || _XOPEN_SOURCE || _POSIX_SOURCE
#ifndef WITH_SDL1
	fsync(fileno(file));
#endif
#endif
	efclose(file);
	
	return true;
}

void JE_initProcessorType(void)
{
	/* SYN: Originally this proc looked at your hardware specs and chose appropriate options. We don't care, so I'll just set
	   decent defaults here. */

	wild = false;
	superWild = false;
	smoothScroll = true;
	explosionTransparent = true;
	filtrationAvail = false;
	background2 = true;
	displayScore = true;

	switch (processorType)
	{
		case 1: /* 386 */
			background2 = false;
			displayScore = false;
			explosionTransparent = false;
			break;
		case 2: /* 486 - Default */
			break;
		case 3: /* High Detail */
			smoothScroll = false;
			break;
		case 4: /* Pentium */
			wild = true;
			filtrationAvail = true;
			break;
		case 5: /* Nonstandard VGA */
			smoothScroll = false;
			break;
		case 6: /* SuperWild */
			wild = true;
			superWild = true;
			filtrationAvail = true;
			break;
	}

	switch (gameSpeed)
	{
		case 1:  /* Slug Mode */
			fastPlay = 3;
			break;
		case 2:  /* Slower */
			fastPlay = 4;
			break;
		case 3: /* Slow */
			fastPlay = 5;
			break;
		case 4: /* Normal */
			fastPlay = 0;
			break;
		case 5: /* Pentium Hyper */
			fastPlay = 1;
			break;
	}

}

void JE_setNewGameSpeed(void)
{
	pentiumMode = false;

	Uint16 speed;
	switch (fastPlay)
	{
	default:
		assert(false);
		// fall through
	case 0:  // Normal
		speed = 0x4300;
		smoothScroll = true;
		frameCountMax = 2;
		break;
	case 1:  // Pentium Hyper
		speed = 0x3000;
		smoothScroll = true;
		frameCountMax = 2;
		break;
	case 2:
		speed = 0x2000;
		smoothScroll = false;
		frameCountMax = 2;
		break;
	case 3:  // Slug mode
		speed = 0x5300;
		smoothScroll = true;
		frameCountMax = 4;
		break;
	case 4:  // Slower
		speed = 0x4300;
		smoothScroll = true;
		frameCountMax = 3;
		break;
	case 5:  // Slow
		speed = 0x4300;
		smoothScroll = true;
		frameCountMax = 2;
		pentiumMode = true;
		break;
	}

	setDelaySpeed(speed);
	setDelay(frameCountMax);
}

const char * get_user_directory(void)
{
#ifdef OPENTYRIAN_DEV_HARNESS
	const char *harness_directory = getenv("OPENTYRIAN_CONFIG_DIR");
	if (harness_directory != NULL)
		return harness_directory;
#endif
	static char user_dir[500] = "";
	
	if (strlen(user_dir) == 0)
	{
#if !defined(TARGET_WIN32) && !defined(WITH_SDL1)
#if defined(ANDROID) || defined(__ANDROID__)
		// OpentyrianActivity creates <internal storage>/save; shared storage isn't writable under scoped storage
		const char *internal_dir = SDL_GetAndroidInternalStoragePath();
		snprintf(user_dir, sizeof(user_dir), "%s/save", internal_dir != NULL ? internal_dir : ".");
#elif defined(VITA)
        snprintf(user_dir, sizeof(user_dir), "ux0:data/opentyrian2000");
#elif defined(WITH_SDL3_ESP)
#if CONFIG_LITTLEFS
        snprintf(user_dir, sizeof(user_dir), "/sd");
#else
        snprintf(user_dir, sizeof(user_dir), "/sd/data");
#endif
#elif defined(WITH_SDL)
#if CONFIG_LITTLEFS
        snprintf(user_dir, sizeof(user_dir), "/sd");
#else
        snprintf(user_dir, sizeof(user_dir), "/sd/data");
#endif
#elif defined(__PS2__)
        snprintf(user_dir, sizeof(user_dir), "mc0:/opentyrian2000");
#elif defined(PSP)
        snprintf(user_dir, sizeof(user_dir), "ms0:/PSP/GAME/opentyrian2000");
#elif defined(__NDS__)
        snprintf(user_dir, sizeof(user_dir), "nitro:/");
#elif defined(__OGC__)
#ifndef HW_RVL
        snprintf(user_dir, sizeof(user_dir), "carda:/");
#else
        snprintf(user_dir, sizeof(user_dir), "sd:/");
#endif
#elif defined(__3DS__)
        snprintf(user_dir, sizeof(user_dir), ".");
#elif defined(__APPLE__) && defined(__MACH__)
        snprintf(user_dir, sizeof(user_dir), "%s", getHomeDir());
#else
		char *xdg_config_home = getenv("XDG_CONFIG_HOME");
		if (xdg_config_home != NULL)
		{
			snprintf(user_dir, sizeof(user_dir), "%s/opentyrian2000", xdg_config_home);
		}
		else
		{
			char *home = getenv("HOME");
			if (home != NULL)
			{
				snprintf(user_dir, sizeof(user_dir), "%s/.config/opentyrian2000", home);
			}
			else
			{
				strlcpy(user_dir, ".", 2);
			}
		}
#endif
#else
		strlcpy(user_dir, ".", 2);
#endif
	}
	
	return user_dir;
}

// for compatibility
Uint8 joyButtonAssign[4] = {1, 4, 5, 5};
Uint8 inputDevice_ = 0, jConfigure = 0, midiPort = 1;
bool configuration_loaded = false;

void JE_loadConfiguration(void)
{
	FILE *fi;
	
	fi = dir_fopen_warn(get_user_directory(), "tyrian.cfg", "rb");
	if (fi && ftell_eof(fi) == 28)
	{
		background2 = 0;
		fread_bool_die(&background2, fi);
		fread_u8_die(&gameSpeed, 1, fi);
		
		fread_u8_die(&inputDevice_, 1, fi);
		fread_u8_die(&jConfigure, 1, fi);
		
		fread_u8_die(&versionNum, 1, fi);
		
		fread_u8_die(&processorType, 1, fi);
		fread_u8_die(&midiPort, 1, fi);
		fread_u8_die(&soundEffects, 1, fi);
		fread_u8_die(&gammaCorrection, 1, fi);
		fread_s8_die(&difficultyLevel, 1, fi);
		
		fread_u8_die(joyButtonAssign, 4, fi);
		
		fread_u16_die(&tyrMusicVolume, 1, fi);
		fread_u16_die(&fxVolume, 1, fi);
		
		fread_u8_die(inputDevice, 2, fi);

		fread_u8_die(dosKeySettings, 8, fi);
		
		efclose(fi);
	}
	else
	{
		_printf("\nInvalid or missing TYRIAN.CFG! Continuing using defaults.\n\n");
		
		soundEffects = 1;
		memcpy(&dosKeySettings, &defaultDosKeySettings, sizeof(dosKeySettings));
		background2 = true;
		tyrMusicVolume = 191;
		fxVolume = 191;
		gammaCorrection = 0;
		processorType = 3;
		gameSpeed = 4;
		versionNum = 3;
	}
	
	load_opentyrian_config();
	
	if (tyrMusicVolume > 255)
		tyrMusicVolume = 255;
	if (fxVolume > 255)
		fxVolume = 255;
	
	set_volume(tyrMusicVolume, fxVolume);

	saves_read();

	JE_initProcessorType();
	configuration_loaded = true;
}

void JE_saveConfiguration(void)
{
	FILE *f;

	// Don't save nothing
	if (!configuration_loaded)
		return;

	saves_write();

	f = dir_fopen_warn(get_user_directory(), "tyrian.cfg", "wb");
	if (f != NULL)
	{
		fwrite_bool_die(&background2, f);
		fwrite_u8_die(&gameSpeed, 1, f);
		
		fwrite_u8_die(&inputDevice_, 1, f);
		fwrite_u8_die(&jConfigure, 1, f);
		
		fwrite_u8_die(&versionNum, 1, f);
		fwrite_u8_die(&processorType, 1, f);
		fwrite_u8_die(&midiPort, 1, f);
		fwrite_u8_die(&soundEffects, 1, f);
		fwrite_u8_die(&gammaCorrection, 1, f);
		fwrite_s8_die(&difficultyLevel, 1, f);
		fwrite_u8_die(joyButtonAssign, 4, f);
		
		fwrite_u16_die(&tyrMusicVolume, f);
		fwrite_u16_die(&fxVolume, f);
		
		fwrite_u8_die(inputDevice, 2, f);
		
		fwrite_u8_die(dosKeySettings, 8, f);
		
#if _POSIX_C_SOURCE >= 1 || _XOPEN_SOURCE || _POSIX_SOURCE
#ifndef WITH_SDL1
		fsync(fileno(f));
#endif
#endif
		efclose(f);
	}
	
	save_opentyrian_config();
}
