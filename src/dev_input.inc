// OTYRINPUT1 stores startup options and normalized keyboard input for every simulation tick. With `pointer 1`, each tick
// also carries a pointer position in classic display coordinates and its buttons, replayed through the window mapping.
typedef struct { Uint8 keys[2], action; Uint16 pointer_x, pointer_y; Uint8 buttons; } InputTick;
static struct
{
	bool loaded, active, live, pointer;
	Uint32 seed;
	unsigned int episode, level, difficulty, speed, christmas, detail, gamma;
	char art[24];
	Uint64 count, elapsed_ns;
	char mode[24], menu[24];
	PlayerItems items[2];
	unsigned long cash[2];
	InputTick *ticks;
	FILE *record;
	char *header;
	struct { char name[64], digest[65]; } data[128];
	unsigned int files;
	InputTick current;
} session;

_Noreturn static void input_fail(const char *message)
{
	fprintf(stderr, "dev input: %s at tick %llu\n", message, (unsigned long long)tick_number);
	exit(EXIT_FAILURE);
}

static bool input_tail(const char *line, int consumed)
{
	return line[consumed] == '\n' ? !line[consumed + 1] : !line[consumed];
}

static void input_numbers(const char *line)
{
	const char *token = strchr(line, ' ');
	if (!token) input_fail("missing input number");
	while (*token)
	{
		while (isspace((unsigned char)*token)) ++token;
		if (!*token) return;
		if (!isdigit((unsigned char)*token)) input_fail("unsigned input number required");
		char *end; errno = 0;
		unsigned long long value = strtoull(token, &end, 10);
		if (errno || value > UINT32_MAX || (*end && !isspace((unsigned char)*end))) input_fail("input number exceeds 32 bits");
		token = end;
	}
}

static void input_session_init(void)
{
	const char *path = getenv("OPENTYRIAN_INPUT");
	if (!path) return;
	FILE *file = fopen(path, "rb");
	if (!file) input_fail("cannot open input");
	char line[512];
	unsigned long long ticks;
	int used = 0;
	unsigned int fields = 0, players = 0;
	if (!fgets(line, sizeof(line), file) || strcmp(line, "OTYRINPUT1\n")) input_fail("bad input version");
	while (fgets(line, sizeof(line), file) && strcmp(line, "begin\n"))
	{
		unsigned int a;
		if (strncmp(line, "mode ", 5) && strncmp(line, "menu ", 5) && strncmp(line, "speed ", 6) && strncmp(line, "data ", 5) && strncmp(line, "art ", 4)) input_numbers(line);

		used = 0;
		if (sscanf(line, "seed %u%n", &a, &used) == 1 && input_tail(line, used))
		{ if (fields & 1) input_fail("duplicate seed"); session.seed = a; fields |= 1; }
		else if (sscanf(line, "mode %23s%n", session.mode, &used) == 1 && input_tail(line, used))
		{ if (fields & 2) input_fail("duplicate mode"); fields |= 2; }
		else if (sscanf(line, "menu %23s%n", session.menu, &used) == 1 && input_tail(line, used))
		{ if (fields & 4) input_fail("duplicate menu"); fields |= 4; }
		else if (sscanf(line, "episode %u%n", &a, &used) == 1 && input_tail(line, used))
		{ if (fields & 8) input_fail("duplicate episode"); session.episode = a; fields |= 8; }
		else if (sscanf(line, "level %u%n", &a, &used) == 1 && input_tail(line, used))
		{ if (fields & 16) input_fail("duplicate level"); session.level = a; fields |= 16; }
		else if (sscanf(line, "difficulty %u%n", &a, &used) == 1 && input_tail(line, used))
		{ if (fields & 32) input_fail("duplicate difficulty"); session.difficulty = a; fields |= 32; }
		else if (sscanf(line, "xmas %u%n", &a, &used) == 1 && input_tail(line, used))
		{ if (fields & 64) input_fail("duplicate xmas"); session.christmas = a; fields |= 64; }
		else if (sscanf(line, "ticks %llu%n", &ticks, &used) == 1 && input_tail(line, used))
		{ if (fields & 128) input_fail("duplicate ticks"); session.count = ticks; fields |= 128; }
		else if (sscanf(line, "detail %u%n", &a, &used) == 1 && input_tail(line, used))
		{ if (fields & 512) input_fail("duplicate detail"); session.detail = a; fields |= 512; }
		else if (sscanf(line, "gamma %u%n", &a, &used) == 1 && input_tail(line, used))
		{ if (fields & 1024) input_fail("duplicate gamma"); session.gamma = a; fields |= 1024; }
		else if (sscanf(line, "art %23s%n", session.art, &used) == 1 && input_tail(line, used))
		{ if (fields & 2048) input_fail("duplicate art"); fields |= 2048; }
		else if (sscanf(line, "pointer %u%n", &a, &used) == 1 && input_tail(line, used))
		{ if (fields & 4096 || a > 1) input_fail("bad pointer"); session.pointer = a; fields |= 4096; }
		else if (!strncmp(line, "speed ", 6))
		{
			char name[24];
			if (fields & 256 || sscanf(line, "speed %23s%n", name, &used) != 1 || !input_tail(line, used)) input_fail("bad speed");
			const char *names[] = { "normal", "turbo", "slug", "slower", "slow" };
			const unsigned int values[] = { 0, 2, 3, 4, 5 };
			bool found = false;
			for (unsigned int i = 0; i < COUNTOF(names); ++i)
				if (!strcmp(name, names[i])) { session.speed = values[i]; found = true; }
			if (!found) input_fail("unknown speed");
			fields |= 256;
		}
		else if (!strncmp(line, "player ", 7))
		{
			unsigned int index, v[10]; unsigned long cash;
			if (sscanf(line, "player %u %u %u %u %u %u %u %u %u %u %u %lu%n", &index,
			           &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8], &v[9], &cash, &used) != 12 ||
			    !input_tail(line, used) || index < 1 || index > 2 || players & (1 << (index - 1))) input_fail("bad player");
			if (v[0] < 1 || v[0] > SHIP_NUM || v[1] < 1 || v[1] > POWER_NUM || v[2] < 1 || v[2] > SHIELD_NUM ||
			    v[3] > PORT_NUM || v[5] > PORT_NUM || v[4] < 1 || v[4] > 11 || v[6] < 1 || v[6] > 11 ||
			    v[7] > OPTION_NUM || v[8] > OPTION_NUM || v[9] > SPECIAL_NUM) input_fail("invalid equipment");
			PlayerItems *p = &session.items[index - 1];
			p->ship = v[0]; p->generator = v[1]; p->shield = v[2];
			p->weapon[0].id = v[3]; p->weapon[0].power = v[4];
			p->weapon[1].id = v[5]; p->weapon[1].power = v[6];
			p->sidekick[0] = v[7]; p->sidekick[1] = v[8]; p->special = v[9];
			p->sidekick_level = index == 2 ? 101 : 0;
			session.cash[index - 1] = cash; players |= 1 << (index - 1);
		}
		else if (!strncmp(line, "data ", 5))
		{
			if (session.files == COUNTOF(session.data)) input_fail("too many data files");
			unsigned int i = session.files;
			if (sscanf(line, "data %63s %64s%n", session.data[i].name, session.data[i].digest, &used) != 2 ||
			    !input_tail(line, used) || strchr(session.data[i].name, '/') || strchr(session.data[i].name, '\\') ||
			    session.data[i].name[0] == '.' || strlen(session.data[i].digest) != 64 ||
			    strspn(session.data[i].digest, "0123456789abcdef") != 64) input_fail("bad data identity");
			for (unsigned int j = 0; j < i; ++j)
				if (!strcmp(session.data[j].name, session.data[i].name)) input_fail("duplicate data identity");
			++session.files;
		}
		else input_fail("unknown header field");
	}
	if (strcmp(line, "begin\n") || (fields & 4095) != 4095 || players != 3 || !session.files || !session.count || session.count > 1000000 ||
	    session.episode < 1 || session.episode > EPISODE_AVAILABLE || !session.level || session.level > 1000 ||
	    session.difficulty < DIFFICULTY_EASY || session.difficulty > DIFFICULTY_NORTANEOUS || session.christmas > 1 || session.detail < 1 || session.detail > 6 || session.gamma > 3)
		input_fail("incomplete or invalid header");
	if (strcmp(session.mode, "story") && strcmp(session.mode, "arcade") && strcmp(session.mode, "two-player") &&
	    strcmp(session.mode, "galaga") && strcmp(session.mode, "timed")) input_fail("unknown mode");
	if (strcmp(session.menu, "none") && strcmp(session.menu, "shop") && strcmp(session.menu, "datacube") &&
	    strcmp(session.menu, "map") && strcmp(session.menu, "setup-all") && strcmp(session.menu, "controller") &&
	    strcmp(session.menu, "saves")) input_fail("unknown menu");
	if (strcmp(session.art, "hd") && strcmp(session.art, "classic")) input_fail("unknown art selection");
	long header_size = ftell(file);
	session.header = malloc(header_size + 1);
	session.ticks = calloc(session.count, sizeof(*session.ticks));
	if (!session.header || !session.ticks || fseek(file, 0, SEEK_SET) || fread(session.header, 1, header_size, file) != (size_t)header_size)
		input_fail("cannot allocate input");
	session.header[header_size] = 0;
	for (Uint64 i = 0; i < session.count; ++i)
	{
		unsigned long long ordinal; unsigned int p1, p2, action, x = 0, y = 0, buttons = 0;
		if (!fgets(line, sizeof(line), file)) input_fail("missing input tick");
		input_numbers(line);
		const int expected = session.pointer ? 7 : 4;
		const int read = session.pointer ? sscanf(line, "I %llu %u %u %u %u %u %u%n", &ordinal, &p1, &p2, &action, &x, &y, &buttons, &used)
		                                 : sscanf(line, "I %llu %u %u %u%n", &ordinal, &p1, &p2, &action, &used);
		if (read != expected || !input_tail(line, used) || ordinal != i || p1 > 255 || p2 > 255 || action > 7 ||
		    x >= CLASSIC_UI_WIDTH || y >= CLASSIC_UI_HEIGHT || buttons > 1) input_fail("invalid or missing input tick");
		session.ticks[i] = (InputTick){ {p1, p2}, action, x, y, buttons };
	}
	if (fgetc(file) != EOF) input_fail("extra input records");
	fclose(file);
	session.loaded = true;
	session.live = getenv("OPENTYRIAN_INPUT_LIVE") && atoi(getenv("OPENTYRIAN_INPUT_LIVE"));
	mt_srand(session.seed);
	const char *record = getenv("OPENTYRIAN_RECORD_INPUT");
	if (record)
	{
		if (!strcmp(record, path)) input_fail("input and recording must differ");
		session.record = fopen(record, "wb");
		if (!session.record || fputs(session.header, session.record) == EOF) input_fail("cannot write input recording");
	}
}

void dev_harness_session_options(void)
{
	if (!session.loaded) return;
	// The pack's sources list every original its importer read, including those it leaves out.
	const PackEntry *sources = pack_find("sources", PACK_RAW);
	if (!sources) input_fail("pack has no sources");
	size_t size;
	const char *text = (const char *)pack_bytes(sources, &size), *end = text + size;
	for (unsigned int i = 0; i < session.files; ++i)
	{
		bool found = false;
		for (const char *line = text; line < end && !found; )
		{
			const char *next = memchr(line, '\n', end - line), *name = next ? memchr(line, '\t', next - line) : NULL;
			if (!next) input_fail("invalid sources entry");
			name = name ? memchr(name + 1, '\t', next - name - 1) : NULL;
			if (name && (size_t)(next - name - 1) == strlen(session.data[i].name) && !memcmp(name + 1, session.data[i].name, next - name - 1))
			{
				if (next - line < 65 || memcmp(line, session.data[i].digest, 64) || line[64] != '\t') input_fail("data identity mismatch");
				found = true;
			}
			line = next + 1;
		}
		if (!found) input_fail("data file missing");
	}
	xmas = session.christmas != 0;
	override_xmas = true;
}

void dev_harness_session_configure(void)
{
	save_load_report();
	if (!session.loaded) return;
	processorType = session.detail;
	gammaCorrection = session.gamma;
	hd_art_enabled = !strcmp(session.art, "hd");
	const unsigned int speed_setting[] = {4, 5, 5, 1, 2, 3};
	gameSpeed = speed_setting[session.speed];
	JE_initProcessorType();
	fastPlay = session.speed;
	JE_setNewGameSpeed();
}

bool dev_harness_start_session(void)
{
	if (save_retry_start()) return true;
	if (!session.loaded) return false;
	if (session.active) input_fail("session returned to title before completion");
	// The title walk runs before the session sets up its game, so the game starts from the session's own state.
	if (!strcmp(session.menu, "saves")) extra_saves_walk();
	JE_initEpisode(session.episode);
	mainLevel = saveLevel = session.level;
	difficultyLevel = initialDifficulty = session.difficulty;
	onePlayerAction = !strcmp(session.mode, "arcade") || !strcmp(session.mode, "timed");
	twoPlayerMode = !strcmp(session.mode, "two-player");
	timedBattleMode = !strcmp(session.mode, "timed");
	timeBattleSelection = 1;
	for (unsigned int i = 0; i < 2; ++i)
	{
		player[i].items = player[i].last_items = session.items[i];
		player[i].cash = session.cash[i];
		player[i].armor = ships[player[i].items.ship].dmg;
		inputDevice[i] = 1;
	}
	if (session.pointer)
	{
		// Player 1 steers with the pointer and keeps the keyboard: inputDevice 0 reads both.
		inputDevice[0] = 0;
		has_mouse = true;
		keyboard_pointer_absolute(true);
#if !defined(ANDROID) && !defined(__ANDROID__)
		// Pointer steering's gain follows the window, so desktop replays use the 1920x1080 window Android runs in.
		video_harness_window_size(1920, 1080);
#endif
	}
	dev_harness_session_configure();
	dev_harness_perf_configure();
	gameLoaded = true;
	session.active = true;
	extra_session_start();
	printf("dev input: start mode=%s level=%u speed=%u xmas=%u ticks=%llu\n", session.mode, session.level,
	       session.speed, session.christmas, (unsigned long long)session.count);
	return true;
}

bool dev_harness_session_active(void) { return session.active; }
const char *dev_harness_session_menu(void) { return session.menu; }
Uint64 dev_harness_frame_number(void) { return frame_number; }

static void input_tick_begin(void)
{
	if (!session.active) return;
	if (tick_number >= session.count) input_fail("extra simulation tick");
	session.current = session.ticks[tick_number];
	if (session.live) session.current = (InputTick){0};
	extra_tick_begin();
	if (!session.live)
	{
		memset(keysactive, 0, sizeof(keysactive));
		newkey = newmouse = keydown = mousedown = false;
		if (session.current.action)
		{
			lastkey_scan = session.current.action & 1 ? SDL_SCANCODE_F1 : session.current.action & 2 ? SDL_SCANCODE_ESCAPE : SDL_SCANCODE_P;
			keysactive[SDL_SCANCODE_F1] = (session.current.action & 1) != 0;
			keysactive[SDL_SCANCODE_ESCAPE] = (session.current.action & 2) != 0;
			keysactive[SDL_SCANCODE_P] = (session.current.action & 4) != 0;
			newkey = keydown = true;
		}
	}
}

void dev_harness_player_keys(unsigned int player_number)
{
	if (!session.active || player_number < 1 || player_number > 2) return;
	if (session.live)
	{
		service_SDL_events(false);
		for (unsigned int i = 0; i < 8; ++i)
			if (keysactive[keySettings[i]]) session.current.keys[player_number - 1] |= 1 << i;
		if (session.pointer && player_number == 1)
			session.current = (InputTick){ { session.current.keys[0], session.current.keys[1] }, session.current.action,
			                               MIN(MAX(mouse_x, 0), CLASSIC_UI_WIDTH - 1), MIN(MAX(mouse_y, 0), CLASSIC_UI_HEIGHT - 1), mouse_pressed[0] };
	}
	else
	{
		for (unsigned int i = 0; i < 8; ++i)
			keysactive[keySettings[i]] = (session.current.keys[player_number - 1] >> i) & 1;
		if (session.pointer && player_number == 1)
		{
			// The recorded classic position goes onto the presented canvas and into the window, then back through the input path.
			Sint32 x = session.current.pointer_x, y = session.current.pointer_y;
			view_classic_to_canvas(&x, &y);
			mapScreenPointToWindow(&x, &y);
			keyboard_pointer_motion(x, y, 0, 0, true);
			mouse_pressed[0] = session.current.buttons;
		}
	}
}

void dev_harness_record_action(void)
{
	if (!session.active || !session.live) return;
	session.current.action = (keysactive[SDL_SCANCODE_F1] ? 1 : 0) |
	                         (keysactive[SDL_SCANCODE_ESCAPE] ? 2 : 0) |
	                         (keysactive[SDL_SCANCODE_P] ? 4 : 0);
}

static void input_tick_end(void)
{
	if (!session.active) return;
	extra_tick_end();
	if (session.record && session.pointer)
		fprintf(session.record, "I %llu %u %u %u %u %u %u\n", (unsigned long long)(tick_number - 1),
		        session.current.keys[0], session.current.keys[1], session.current.action,
		        session.current.pointer_x, session.current.pointer_y, session.current.buttons);
	else if (session.record)
		fprintf(session.record, "I %llu %u %u %u\n", (unsigned long long)(tick_number - 1),
		        session.current.keys[0], session.current.keys[1], session.current.action);
	if (all_players_dead() && ((!onePlayerAction && !twoPlayerMode) ||
	    (*player[0].lives <= 1 && (!twoPlayerMode || *player[1].lives <= 1)))) input_fail("bot exhausted all lives");
	if (tick_number != session.count) return;
	if (!strcmp(session.mode, "galaga") && !galagaMode) input_fail("Galaga script was not reached");
	if (!strcmp(session.mode, "timed") && !levelTimer) input_fail("timed battle countdown was not reached");
	if (golden) fprintf(golden, "E %llu %llu session-end\n", (unsigned long long)frame_number, (unsigned long long)tick_number);
	if (session.record) fclose(session.record);
	printf("dev input: session-end frames=%llu ticks=%llu game_ns=%llu mode=%s armor=%u,%u cash=%lu,%lu\n",
	       (unsigned long long)frame_number, (unsigned long long)tick_number, (unsigned long long)session.elapsed_ns,
	       session.mode, player[0].armor, player[1].armor, player[0].cash, player[1].cash);
	diagnostics_report();
	exit(EXIT_SUCCESS);
}
