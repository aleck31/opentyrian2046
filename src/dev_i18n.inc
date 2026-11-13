static unsigned i18n_setup_step;

static void fixture_i18n_saved_language(const char *expected)
{
	Config config = {0};
	FILE *file = dir_fopen_die(get_user_directory(), "opentyrian.cfg", "r");
	if (!config_parse(&config, file)) abort();
	fclose(file);
	ConfigSection *section = config_find_section(&config, "language", NULL);
	const char *value = NULL;
	if (!section || !config_get_string_option(section, "story", &value) || strcmp(value, expected)) abort();
	config_deinit(&config);
}

static bool fixture_i18n_setup_events(bool clear_new)
{
	if (clear_new)
	{
		newkey = newmouse = new_text = keydown = mousedown = false;
		memset(keysactive, 0, sizeof(keysactive));
		return true;
	}
	if (!i18n_setup_ready) return true;
	i18n_setup_ready = false;
	static const struct { int selection, picker_value; SDL_Scancode key; } steps[] = {
		{0, -1, SDL_SCANCODE_DOWN}, {1, -1, SDL_SCANCODE_DOWN}, {2, -1, SDL_SCANCODE_DOWN},
		{3, -1, SDL_SCANCODE_RETURN}, {3, 0, SDL_SCANCODE_DOWN}, {3, 1, SDL_SCANCODE_RETURN},
		{3, -1, SDL_SCANCODE_RETURN}, {3, 1, SDL_SCANCODE_UP}, {3, 0, SDL_SCANCODE_RETURN},
		{3, -1, SDL_SCANCODE_DOWN}, {4, -1, SDL_SCANCODE_RETURN}
	};
	if (i18n_setup_step >= COUNTOF(steps)) abort();
	int value = steps[i18n_setup_step].picker_value;
	if (i18n_setup_menu != 1 || i18n_setup_selection != steps[i18n_setup_step].selection ||
	    (value < 0 ? i18n_setup_picker != 0 :
	     i18n_setup_picker == 0 || i18n_setup_value != value || i18n_setup_count != 2)) abort();
	if (i18n_setup_step == 6 || i18n_setup_step == 9)
	{
		bool chinese = i18n_setup_step == 6;
		if (i18n_chinese != chinese) abort();
		fixture_i18n_saved_language(chinese ? "zh" : "en");
	}
	SDL_Log("i18n language: step=%u menu=%d selection=%d picker=%d value=%d\n",
	        i18n_setup_step, i18n_setup_menu, i18n_setup_selection, i18n_setup_picker, i18n_setup_value);
	lastkey_scan = steps[i18n_setup_step++].key;
	lastkey_mod = 0;
	if (i18n_setup_step == 7 || i18n_setup_step == 9)
	{
		mouse_x = lastmouse_x = 185;
		mouse_y = lastmouse_y = 103;
		lastmouse_but = SDL_BUTTON_LEFT;
		newmouse = mousedown = true;
	}
	else
	{
		keysactive[lastkey_scan] = true;
		newkey = keydown = true;
	}
	return true;
}

static void fixture_i18n_language(void)
{
	i18n_setup_fixture = true;
	i18n_chinese = false;
	setupMenu();
	if (i18n_setup_step != 11 || i18n_chinese) abort();
	i18n_setup_fixture = false;
	SDL_Log("i18n language: English/Chinese picker and saved config pass\n");
}

static void fixture_i18n_font(void)
{
	SDL_Surface *surface = render_create_target(320, 200, 2);
	fixture_surface = surface;
	if (!cjk_font_handles("中文") || cjk_font_width("中文", TINY_FONT) != 12 ||
	    cjk_font_width("中文", SMALL_FONT_SHAPES) != 24 || cjk_font_supports("\xf4\x8f\xbf\xbf")) abort();
	render_fill(surface, 0, 0, 320, 200, 0x52);
	cjk_font_draw(surface, 10, 10, "中文", TINY_FONT, RENDER_HV, 14, 0);
	cjk_font_draw(surface, 10, 40, "中文", SMALL_FONT_SHAPES, RENDER_HV, 14, 0);
	dev_harness_frame(surface);
	RenderTarget target = render_target(surface);
	for (int y = 0; y < 32; ++y)
		for (int x = 0; x < 48; ++x)
			if (target.pixels[(80 + y) * target.physical_pitch + 20 + x] !=
			    target.pixels[(20 + y / 2) * target.physical_pitch + 20 + x / 2]) abort();
	const RenderEffect effects[] = {RENDER_HV, RENDER_HV_BLEND, RENDER_BLACK, RENDER_DARK};
	for (unsigned i = 0; i < COUNTOF(effects); ++i)
	{
		render_fill(surface, 0, 0, 320, 200, 0x52);
		cjk_font_draw(surface, -3, -2, "中文，！？", TINY_FONT, effects[i], 7, -3);
		cjk_font_draw(surface, 312, 193, "中文", TINY_FONT, effects[i], 15, 6);
		dev_harness_frame(surface);
	}
	cjk_font_shutdown();
	SDL_Log("i18n font: 5 native/menu nearest, palette and clipping frames pass\n");
	exit(EXIT_SUCCESS);
}

static void fixture_i18n_story_screen(unsigned episode, unsigned record, const char *context, unsigned *screens, unsigned *translated)
{
	i18n_fixture_input = true;
	i18n_chinese = true;
	JE_loadPic(VGAScreen, 2, false);
	memcpy(colors, palettes[7], sizeof(colors));
	set_palette(colors, 0, 255);
	frameCountMax = 0;
	levelWarningDisplay = warningRed = ESCPressed = false;
	Uint64 before = frame_number;
	JE_displayText();
	SDL_Log("i18n screen: episode=%u block=%u context=%s lines=%u translated=%d frames=%llu-%llu\n",
	        episode, record, context, levelWarningLines, i18n_story_screen, (unsigned long long)before, (unsigned long long)(frame_number - 1));
	if (i18n_story_screen) ++*translated;
	++*screens;
}

static void fixture_i18n_story(void)
{
	fixture_i18n_language();
	unsigned screens = 0, translated = 0, source_lines = 0;
	for (unsigned episode = 1; episode <= 5; ++episode)
	{
		char filename[32], text[256];
		snprintf(filename, sizeof(filename), "levels%u.dat", episode);
		FILE *file = dir_fopen_die(data_dir(), filename, "rb");
		unsigned record = 0, block = 0;
		const char *context = NULL;
		levelWarningLines = 0;
		i18n_story_screen = false;
		while (!feof(file))
		{
			int next = fgetc(file);
			if (next == EOF) break;
			ungetc(next, file);
			i18n_read_story(text, sizeof(text), file, &record);
			if (text[0] == ']' || text[0] == '*')
			{
				if (context && levelWarningLines) fixture_i18n_story_screen(episode, block, context, &screens, &translated);
				context = text[0] == ']' && text[1] == 'W' ? "briefing" :
				          text[0] == ']' && text[1] == 'Q' ? "hint" : NULL;
				block = record;
				levelWarningLines = 0;
				i18n_story_screen = false;
				continue;
			}
			if (!context) continue;
			if (text[0] == '#')
			{
				if (levelWarningLines) fixture_i18n_story_screen(episode, block, context, &screens, &translated);
				if (!strcmp(context, "briefing")) context = NULL;
				levelWarningLines = 0;
				i18n_story_screen = false;
				continue;
			}
			if (levelWarningLines == COUNTOF(levelWarningText)) abort();
			i18n_chinese = true;
			const char *story = i18n_story(episode, record, context, text);
			strlcpy(levelWarningText[levelWarningLines++], story, sizeof(levelWarningText[0]));
			++source_lines;
		}
		if (context && levelWarningLines) fixture_i18n_story_screen(episode, block, context, &screens, &translated);
		fclose(file);
	}
	if (source_lines != 447 || translated < 5) abort();
	// A multi-page warning exercises wrapping, punctuation and highlight continuation.
	levelWarningLines = 12;
	for (unsigned line = 0; line < levelWarningLines; ++line)
	{
		levelWarningText[line][0] = '\0';
		for (unsigned i = 0; i < 16; ++i) strlcat(levelWarningText[line], "中文（中文），中文。", sizeof(levelWarningText[line]));
	}
	i18n_story_screen = true;
	fixture_i18n_story_screen(0, 0, "layout-stress", &screens, &translated);
	warningRed = true;
	frameCountMax = 1;
	cjk_out_char_glow(10, 10, "中文");
	SDL_Log("i18n story: %u screens, %u translated blocks, %u original story lines\n", screens, translated, source_lines);
	cjk_font_shutdown();
	i18n_shutdown();
	exit(EXIT_SUCCESS);
}
