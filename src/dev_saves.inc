// OPENTYRIAN_SAVE_TEST fixtures for the save paths no gate reaches. `load` reports what the configuration loader read
// and saves it again. `retry` with OPENTYRIAN_SAVE_CASE=MODE:START starts a game through the mode's real entry, at
// episode 1 section 3 (`level`) or at the section 40 savepoint `s b I` (`savepoint`), loses the next level it plays and
// reports the state the retry starts from, or the return to the title when there is none. `progress` with
// OPENTYRIAN_SAVE_CASE=MODE starts the mode's first episode, wins each level and reports the difficulty at each level
// start, up to the next episode's first. MODE:quit stops at the menu after the first won level and reports the game
// there; MODE:resume resumes the latest save and reports the game at the menu it enters. MODE:rich earns a score that
// would raise the difficulty under the score rule.
static const struct { const char *name; int gameplay; } save_modes[] = {
	{ "full", 0 }, { "arcade", 1 }, { "timed", 2 }, { "two-player", 3 }, { "super-arcade", -1 }, { "super-tyrian", -1 }
};
enum { SAVE_RETRY_LOSS_TICK = 35 };
static SDL_Scancode save_retry_key(void);

static struct
{
	bool load, load_done, progress;
	int mode;               // save_modes index for `retry` and `progress`; -1 otherwise
	bool savepoint;
	const char *name;
	unsigned int levels;    // level starts seen
	Uint64 loss_tick;
	bool lost;
	enum { MENU_NONE, MENU_QUIT, MENU_RESUME, MENU_RICH } menu;
	unsigned int wins;
} save_test = { .mode = -1 };

static void save_test_init(void)
{
	const char *test = getenv("OPENTYRIAN_SAVE_TEST");
	if (!test) return;
	setvbuf(stdout, NULL, _IOLBF, 0);
	if (!strcmp(test, "load"))
	{
		save_test.load = true;
		return;
	}
	const char *selected = getenv("OPENTYRIAN_SAVE_CASE");
	save_test.progress = !strcmp(test, "progress");
	if ((strcmp(test, "retry") && !save_test.progress) || !selected)
		input_fail("OPENTYRIAN_SAVE_TEST is load, or retry or progress with OPENTYRIAN_SAVE_CASE");
	if (save_test.progress)
	{
		const char *menu = strchr(selected, ':');
		const size_t length = menu ? (size_t)(menu - selected) : strlen(selected);
		for (unsigned int i = 0; i < COUNTOF(save_modes); ++i)
			if (strlen(save_modes[i].name) == length && !strncmp(selected, save_modes[i].name, length))
				save_test.mode = i;
		static const char *const menus[] = { "", ":quit", ":resume", ":rich" };
		const char *suffix = menu ? menu : "";
		save_test.menu = COUNTOF(menus);
		for (unsigned int i = 0; i < COUNTOF(menus); ++i)
			if (!strcmp(suffix, menus[i]))
				save_test.menu = i;
		if (save_test.menu == COUNTOF(menus)) input_fail("unknown OPENTYRIAN_SAVE_CASE");
		if (save_test.mode < 0) input_fail("unknown OPENTYRIAN_SAVE_CASE");
		save_test.name = selected;
		front_start(save_retry_key, true);
		return;
	}
	const char *start = strchr(selected, ':');
	if (!start) input_fail("OPENTYRIAN_SAVE_CASE is MODE:level or MODE:savepoint");
	for (unsigned int i = 0; i < COUNTOF(save_modes); ++i)
		if (strlen(save_modes[i].name) == (size_t)(start - selected) && !strncmp(selected, save_modes[i].name, start - selected))
			save_test.mode = i;
	save_test.savepoint = !strcmp(start + 1, "savepoint");
	// A timed battle plays its own section and never reaches the savepoint.
	if (save_test.mode < 0 || (!save_test.savepoint && strcmp(start + 1, "level")) ||
	    (save_test.savepoint && !strcmp(save_modes[save_test.mode].name, "timed")))
		input_fail("unknown OPENTYRIAN_SAVE_CASE");
	save_test.name = selected;
	// From the intro on: unpublished waits get Return.
	front_start(save_retry_key, true);
}

static void save_print_saved_items(const char *label, const SaveItems *items)
{
	printf(" %s=ship:%u,front:%u,rear:%u,mode:%u,left:%u,right:%u,generator:%u,shield:%u,special:%u,"
	       "sidekick_level:%u,sidekick_series:%u", label, items->ship, items->front, items->rear,
	       items->super_arcade_mode, items->sidekick[0], items->sidekick[1], items->generator, items->shield,
	       items->special, items->sidekick_level, items->sidekick_series);
}

static const char *const save_mode_names[GAME_MODE_COUNT] = { "full", "arcade", "two-player", "super-arcade", "super-tyrian", "timed" };
static const char *const save_page_names[PAGE_COUNT] = { "full", "two-player", "arcade" };

static void save_print_row(SavePage page, unsigned int row)
{
	const SaveGame *save = &saves.rows[page][row];
	char label[16];
	snprintf(label, sizeof(label), row == ROW_LATEST ? "latest" : "%u", row + 1);
	printf("save-test: row %s %s mode=%s level=%u episode=%u name='%.14s' level_name='%s' cash=%d,%d power=%u,%u cubes=%u "
	       "difficulty=%u initial_difficulty=%u secret_hint=%u input=%u,%u repeated=%u", save_page_names[page], label,
	       save->mode < GAME_MODE_COUNT ? save_mode_names[save->mode] : "?", save->level, save->episode, save->name,
	       save->level_name, save->cash[0], save->cash[1], save->power[0], save->power[1], save->cubes, save->difficulty,
	       save->initial_difficulty, save->secret_hint, save->input[0], save->input[1], save->game_has_repeated);
	save_print_saved_items("items", &save->items[0]);
	printf(",initial_episode:%u", save->initial_episode);
	save_print_saved_items("last", &save->items[1]);
	printf("\n");
}

static void save_print_items(const char *label, const PlayerItems *items)
{
	printf(" %s=ship:%u,front:%u/%u,rear:%u/%u,mode:%u,left:%u,right:%u,generator:%u,shield:%u,special:%u,"
	       "sidekick_level:%u,sidekick_series:%u", label, items->ship, items->weapon[FRONT_WEAPON].id,
	       items->weapon[FRONT_WEAPON].power, items->weapon[REAR_WEAPON].id, items->weapon[REAR_WEAPON].power,
	       items->super_arcade_mode, items->sidekick[LEFT_SIDEKICK], items->sidekick[RIGHT_SIDEKICK], items->generator,
	       items->shield, items->special, items->sidekick_level, items->sidekick_series);
}

// The flags, items, cash and level a game starts its next JE_loadMap from, then the three latest rows.
static void save_print_state(const char *phase)
{
	printf("save-test: retry case=%s phase=%s main_level=%u save_level=%u episode=%u initial_episode=%u "
	       "level_name='%s' one_player_action=%u two_player=%u timed=%u super_arcade=%u super_tyrian=%u galaga=%u "
	       "difficulty=%d initial_difficulty=%d repeated=%u secret_hint=%u cubes=%u input=%u,%u cash=%lu,%lu game_mode=%s",
	       save_test.name, phase, mainLevel, saveLevel, episodeNum, initial_episode_num, lastLevelName,
	       onePlayerAction, twoPlayerMode, timedBattleMode, superArcadeMode, superTyrian, galagaMode,
	       difficultyLevel, initialDifficulty, gameHasRepeated, secretHint, cubeMax, inputDevice[0], inputDevice[1],
	       player[0].cash, player[1].cash, save_mode_names[game_mode]);
	save_print_items("p1", &player[0].items);
	save_print_items("p1_last", &player[0].last_items);
	save_print_items("p2", &player[1].items);
	printf("\n");
	for (SavePage page = 0; page < PAGE_COUNT; ++page)
		save_print_row(page, ROW_LATEST);
}

static void save_load_report(void)
{
	if (!save_test.load || save_test.load_done) return;
	save_test.load_done = true;
	Digest digest;
	unsigned char rng[20];
	char text[41];
	digest_init(&digest, 160);
	mt_state_digest(&digest);
	digest_final(&digest, rng);
	digest_hex(rng, sizeof(rng), text);
	printf("save-test: load rng=%s\n", text);
	for (SavePage page = 0; page < PAGE_COUNT; ++page)
		for (unsigned int row = 0; row <= ROW_LATEST; ++row)
			if (save_row(page, row))
				save_print_row(page, row);
	for (unsigned int table = 0; table < COUNTOF(saves.scores); ++table)
	{
		printf("save-test: scores %u", table);
		for (unsigned int i = 0; i < COUNTOF(saves.scores[0]); ++i)
			printf(" %d/%u/'%s'", saves.scores[table][i].score, saves.scores[table][i].difficulty,
			       saves.scores[table][i].playerName);
		printf("\n");
	}
	JE_saveConfiguration();
	printf("save-test: load saved\n");
	exit(EXIT_SUCCESS);
}

// What Resume restores at the menu before a level, then the game stops there.
_Noreturn static void save_print_menu(void)
{
	printf("save-test: menu case=%s episode=%u main_level=%u save_level=%u level_name='%s' cash=%lu,%lu levels_finished=%u "
	       "difficulty=%d initial_difficulty=%d cubes=%u game_mode=%s one_player_action=%u super_arcade=%u super_tyrian=%u "
	       "shop_menu=%d", save_test.name, episodeNum, mainLevel, saveLevel, lastLevelName, player[0].cash, player[1].cash,
	       levels_finished, difficultyLevel, initialDifficulty, cubeMax, save_mode_names[game_mode], onePlayerAction,
	       superArcadeMode, superTyrian, front.page);
	save_print_items("p1", &player[0].items);
	// The shop reads only these of player 1's last items.
	const PlayerItems *last = &player[0].last_items;
	printf(" p1_last=ship:%u,front:%u,rear:%u,shield:%u,generator:%u,left:%u,right:%u\n", last->ship,
	       last->weapon[FRONT_WEAPON].id, last->weapon[REAR_WEAPON].id, last->shield, last->generator,
	       last->sidekick[LEFT_SIDEKICK], last->sidekick[RIGHT_SIDEKICK]);
	exit(EXIT_SUCCESS);
}

// Menus reached through the mode's entry choose the mode, New Game at a Resume prompt, episode 1 and the default
// difficulty; the shop plays the next level, from the map's first destination in a full game.
static SDL_Scancode save_retry_key(void)
{
	const char *screen = front.screen;
	if (!strcmp(screen, "gameplay"))
		return front.selection == save_modes[save_test.mode].gameplay ? SDL_SCANCODE_RETURN : SDL_SCANCODE_DOWN;
	if (!strcmp(screen, "resume"))
		return front.selection == (save_test.menu == MENU_RESUME ? 0 : 1) ? SDL_SCANCODE_RETURN : SDL_SCANCODE_DOWN;
	if (!strcmp(screen, "episode") || !strcmp(screen, "difficulty") || !strcmp(screen, "timed"))
		return SDL_SCANCODE_RETURN;
	if (!strcmp(screen, "shop"))
	{
		if ((save_test.menu == MENU_QUIT && save_test.wins) || save_test.menu == MENU_RESUME)
			save_print_menu();
		if (front.page == 0) return front.selection < 6 ? SDL_SCANCODE_DOWN : SDL_SCANCODE_RETURN;
		if (front.page == 3) return SDL_SCANCODE_RETURN;
		// 2 Player Arcade, 1 Player Arcade and Super Tyrian shops: Play Next Level is the first row.
		if ((front.page == 9 || front.page == 10 || front.page == 13) && front.selection == 2) return SDL_SCANCODE_RETURN;
	}
	fprintf(stderr, "save-test: no input for screen=%s page=%d selection=%d\n", screen, front.page, front.selection);
	input_fail("retry fixture reached an unexpected screen");
}

static bool save_retry_start(void)
{
	if (save_test.mode < 0) return false;
	if (save_test.levels)
	{
		// The game went back to the title without a retry.
		if (!save_test.lost) input_fail("retry fixture returned to the title before losing");
		save_print_state("title");
		printf("save-test: retry done keys=%u\n", front.keys);
		exit(EXIT_SUCCESS);
	}
	const char *mode = save_modes[save_test.mode].name;
	const bool started = !strcmp(mode, "super-arcade") ? newSuperArcadeGame(0) :
	                     !strcmp(mode, "super-tyrian") ? newSuperTyrianGame() : newGame();
	if (!started) input_fail("retry fixture did not start its game");
	// A timed battle starts at its episode's first section, which jumps to the chosen battle.
	if (strcmp(mode, "timed") && !save_test.progress) mainLevel = save_test.savepoint ? 40 : 3;
	return true;
}

void dev_harness_level_begin(void)
{
	if (save_test.mode < 0) return;
	if (save_test.progress)
	{
		printf("save-test: progress case=%s episode=%u main_level=%u levels_finished=%u difficulty=%d "
		       "initial_difficulty=%d game_mode=%s\n", save_test.name, episodeNum, mainLevel, levels_finished,
		       difficultyLevel, initialDifficulty, save_mode_names[game_mode]);
		if (save_test.levels++ && episodeNum != 1)
		{
			printf("save-test: progress done keys=%u\n", front.keys);
			exit(EXIT_SUCCESS);
		}
		save_test.lost = false;
		save_test.loss_tick = tick_number + SAVE_RETRY_LOSS_TICK;
		return;
	}
	if (save_test.levels++)
	{
		if (!save_test.lost || player[0].is_alive) input_fail("retry fixture did not lose its level");
		save_print_state("retry");
		printf("save-test: retry done keys=%u\n", front.keys);
		exit(EXIT_SUCCESS);
	}
	save_print_state("start");
	save_test.loss_tick = tick_number + SAVE_RETRY_LOSS_TICK;
}

// Every player loses all lives at once, through the damage path; Return dismisses the game-over banner.
static void save_retry_tick(void)
{
	if (save_test.mode < 0 || !save_test.levels) return;
	if (save_test.progress)
	{
		if (save_test.menu == MENU_RESUME) input_fail("Resume played a level before the menu");
		// Each level ends won, having earned 1000, or a fortune when rich.
		if (!save_test.lost && tick_number >= save_test.loss_tick)
		{
			reallyEndLevel = save_test.lost = true;
			player[0].cash += save_test.menu == MENU_RICH ? 10000000 : 1000;
			++save_test.wins;
		}
		return;
	}
	if (save_test.lost && allPlayersGone) front.gameplay_key = true;
	if (save_test.lost || tick_number < save_test.loss_tick) return;
	for (unsigned int p = 0; p < (twoPlayerMode ? 2u : 1u); ++p)
	{
		if (onePlayerAction || twoPlayerMode) *player[p].lives = 1;
		player[p].shield = 0;
		while (player[p].is_alive) JE_playerDamage(255, &player[p]);
	}
	save_test.lost = true;
	printf("save-test: retry case=%s lost tick=%llu main_level=%u level_name='%s' episode=%u\n", save_test.name,
	       (unsigned long long)tick_number, mainLevel, levelName, episodeNum);
}
