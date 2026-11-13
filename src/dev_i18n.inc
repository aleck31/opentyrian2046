static void fixture_i18n_font(void)
{
	SDL_Surface *surface = render_create_target(320, 200, 2);
	fixture_surface = surface;
	if (!cjk_font_handles("中文") || cjk_font_width("中文", TINY_FONT) != 12 || cjk_font_supports("\xf4\x8f\xbf\xbf")) abort();
	render_fill(surface, 0, 0, 320, 200, 0x52);
	cjk_font_draw(surface, 10, 10, "中文", TINY_FONT, RENDER_HV, 14, 0);
	dev_harness_frame(surface);
	const RenderEffect effects[] = {RENDER_HV, RENDER_HV_BLEND, RENDER_BLACK, RENDER_DARK};
	for (unsigned i = 0; i < COUNTOF(effects); ++i)
	{
		render_fill(surface, 0, 0, 320, 200, 0x52);
		cjk_font_draw(surface, -3, -2, "中文，！？", TINY_FONT, effects[i], 7, -3);
		cjk_font_draw(surface, 312, 193, "中文", TINY_FONT, effects[i], 15, 6);
		dev_harness_frame(surface);
	}
	cjk_font_shutdown();
	printf("i18n font: 5 native-density palette and clipping frames pass\n");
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
	fprintf(stderr, "i18n screen: episode=%u block=%u context=%s lines=%u translated=%d frames=%llu-%llu\n",
	        episode, record, context, levelWarningLines, i18n_story_screen, (unsigned long long)before, (unsigned long long)(frame_number - 1));
	if (i18n_story_screen) ++*translated;
	++*screens;
}

static void fixture_i18n_story(void)
{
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
	printf("i18n story: %u screens, %u translated blocks, %u original story lines\n", screens, translated, source_lines);
	cjk_font_shutdown();
	i18n_shutdown();
	exit(EXIT_SUCCESS);
}
