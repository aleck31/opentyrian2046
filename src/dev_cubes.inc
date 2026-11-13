static unsigned cube_fixture_step, cube_fixture_episode, cube_fixture_index;
static unsigned cube_fixture_viewers;
static Uint64 cube_ready_frame, cube_emitted_frame;
static int cube_fixture_end;
static const char *cube_fixture_kind;

void dev_harness_cube_poll(int menu, int selection, int scroll, int rows, bool translated, bool presented)
{
	if (!cube_fixture) return;
	cube_fixture_menu = menu;
	cube_fixture_selection = selection;
	cube_fixture_scroll = scroll;
	cube_fixture_rows = rows;
	cube_fixture_translated = translated;
	cube_ready_frame = frame_number + !presented;
	cube_poll_ready = true;
}

static bool fixture_cube_events(bool clear_new)
{
	if (clear_new)
	{
		newkey = newmouse = new_text = keydown = mousedown = false;
		memset(keysactive, 0, sizeof(keysactive));
		return true;
	}
	if (!cube_poll_ready || frame_number < cube_ready_frame || frame_number <= cube_emitted_frame) return true;
	cube_poll_ready = false;
	static const SDL_Scancode keys[] = {
		SDL_SCANCODE_RETURN, SDL_SCANCODE_RETURN, SDL_SCANCODE_END,
		SDL_SCANCODE_PAGEUP, SDL_SCANCODE_HOME, SDL_SCANCODE_PAGEDOWN,
		SDL_SCANCODE_DOWN, SDL_SCANCODE_UP, SDL_SCANCODE_HOME,
		SDL_SCANCODE_ESCAPE, SDL_SCANCODE_ESCAPE, SDL_SCANCODE_UNKNOWN
	};
	if (cube_fixture_step >= COUNTOF(keys)) abort();
	unsigned step = cube_fixture_step;
	cube_emitted_frame = frame_number;
	int menu = step == 0 || step == 11 ? 0 : step == 1 || step == 10 ? 7 : 8;
	if (cube_fixture_menu != menu) abort();
	if (step == 2)
	{
		if (!cube_fixture_translated || cube_fixture_scroll != 0) abort();
		cube_fixture_end = MAX(cube_fixture_rows - 9, 0) * 12;
		if (!strcmp(cube_fixture_kind, "long") && cube_fixture_rows <= 90) abort();
		if (!strcmp(cube_fixture_kind, "short") && cube_fixture_rows != 1) abort();
		++cube_fixture_viewers;
	}
	if (menu == 8)
	{
		const int expected[] = {0, 0, 0, cube_fixture_end, MAX(cube_fixture_end - 2, 0), 0,
		                        MIN(2, cube_fixture_end), MIN(3, cube_fixture_end), MAX(MIN(3, cube_fixture_end) - 1, 0), 0};
		if (cube_fixture_scroll != expected[step]) abort();
	}
	SDL_Log("i18n cube: episode=%u cube=%u kind=%s step=%u menu=%d rows=%d scroll=%d frame=%llu",
	        cube_fixture_episode, cube_fixture_index, cube_fixture_kind, step, menu,
	        cube_fixture_rows, cube_fixture_scroll, (unsigned long long)(frame_number - 1));
	if (step == 11) jumpSection = true;
	memset(keysactive, 0, sizeof(keysactive));
	lastkey_scan = keys[cube_fixture_step++];
	lastkey_mod = 0;
	keysactive[lastkey_scan] = true;
	newkey = keydown = true;
	return true;
}

static void fixture_cube_open(unsigned index, const char *kind, const char *paragraph)
{
	cube_fixture_step = 0;
	cube_fixture_index = index;
	cube_fixture_kind = kind;
	cube_poll_ready = false;
	cube_emitted_frame = frame_number;
	cubeMax = 1;
	cubeList[0] = index;
	jumpSection = gameLoaded = false;
	game_menu_cube_fixture(paragraph);
	JE_itemScreen();
	game_menu_cube_fixture(NULL);
	if (cube_fixture_step != 12) abort();
	memset(keysactive, 0, sizeof(keysactive));
	newkey = keydown = false;
}

static void fixture_i18n_cubes(void)
{
	bool smoke = !strcmp(getenv("OPENTYRIAN_RASTER_TEST"), "i18n-cubes-smoke");
	const unsigned counts[] = {0, 37, 12, 21, 64, 12};
	unsigned source_cubes = 0;
	cube_fixture = true;
	i18n_chinese = true;
	frameCountMax = 0;
	for (unsigned episode = 1; episode <= 5; ++episode)
	{
		JE_initEpisode(episode);
		JE_initPlayerData();
		onePlayerAction = twoPlayerMode = superTyrian = false;
		cube_fixture_episode = episode;
		char filename[32], text[256];
		snprintf(filename, sizeof(filename), "cubetxt%u.dat", episode);
		FILE *file = dir_fopen_die(data_dir(), filename, "rb");
		unsigned index = 0, fields = 0, populated = 0;
		for (;;)
		{
			int next = fgetc(file);
			if (next == EOF) break;
			ungetc(next, file);
			read_encrypted_pascal_string(text, sizeof(text), file);
			if (!strcmp(text, "*")) break;
			if (text[0] == '*') { ++index; fields = 0; }
			else if (++fields == 2)
			{
				++populated;
				if (!smoke || populated == 1 || (episode == 5 && index == 12))
				{
					fixture_cube_open(index, "source", NULL);
					++source_cubes;
				}
			}
		}
		fclose(file);
		if (populated != counts[episode]) abort();
	}
	char *long_text = calloc(401, strlen("中文（中文），中文。"));
	if (!long_text) abort();
	for (unsigned i = 0; i < 400; ++i) strcat(long_text, "中文（中文），中文。");
	fixture_cube_open(1, "long", long_text);
	free(long_text);
	fixture_cube_open(1, "short", "中文。");
	cube_fixture = false;
	cjk_font_shutdown();
	i18n_shutdown();
	SDL_Log("i18n cubes: %u source cubes, %u viewers, all five episodes and short/long scrolling pass", source_cubes, cube_fixture_viewers);
	exit(EXIT_SUCCESS);
}
