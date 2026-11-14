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

// v1.0's hand-drawn menu 中 and 文, brightness in hex.
static const char *const fixture_v1_menu_glyphs[2][10] = {
	{ ".....fe.....", ".....dd.....", "feeeeddfeeee", "dddddddddddd", "dd...dd...dd",
	  "dd...dd...dd", "dddddddddddd", "dddddddddddd", ".....dd.....", ".....dd....." },
	{ ".....fe.....", ".....dd.....", "feeeeddfeeee", "dddddddddddd", "..ddb...ddb.",
	  "...ddb.ddb..", "....dddd....", "....dddd....", "..dddc.dddb.", "ddd......ddd" },
};

// The menu face's lighting: body 13; a column's topmost ink is lit, 15 where a lit run starts and 14 after.
static void fixture_ramp(const Uint8 *ink, int width, int height, Uint8 *out)
{
	for (int x = 0; x < width; ++x)
	{
		bool lit = true;
		for (int y = 0; y < height; ++y)
		{
			const int i = y * width + x;
			out[i] = !ink[i] ? 0 : !lit ? 13 : x > 0 && out[i - 1] >= 14 ? 14 : 15;
			lit &= !ink[i];
		}
	}
}

// One of the drawing wrappers; JE_outText, JE_textShade and JE_outCharGlow (on VGAScreen) draw the tiny face, text_glow the story face.
static void fixture_i18n_wrapper(SDL_Surface *surface, unsigned wrapper, int x, int y, const char *text, unsigned font)
{
	switch (wrapper)
	{
	case 0: JE_dString(surface, x, y, text, font); break;
	case 1: JE_outText(surface, x, y, text, 6, 10); break;  // HV_UNSAFE overflows into the next hue
	case 2: JE_outTextModify(surface, x, y, text, 7, 3, font); break;
	case 3: JE_outTextAdjust(surface, x, y, text, 12, -3, font, true); break;
	case 4: JE_outTextAndDarken(surface, x, y, text, 4, 1, font); break;
	case 5: draw_font_hv(surface, x, y, text, font, left_aligned, 14, 1); break;
	case 6: draw_font_hv_blend(surface, x, y, text, font, left_aligned, 7, 2); break;
	case 7: draw_font_dark(surface, x, y, text, font, left_aligned, false); break;
	case 8: draw_font_hv_shadow(surface, x, y, text, font, left_aligned, 4, -1, false, 2); break;
	case 9: draw_font_hv_full_shadow(surface, x, y, text, font, left_aligned, 9, 0, true, 1); break;
	case 10: JE_textShade(surface, x, y, text, 11, 5, PART_SHADE); break;
	case 11: JE_outCharGlow(x, y, text); break;
	case 12: text_glow(x, y, text, FACE_STORY, 11); break;
	}
}

static const char *const fixture_i18n_wrapper_names[] = {
	"JE_dString", "JE_outText", "JE_outTextModify", "JE_outTextAdjust", "JE_outTextAndDarken", "draw_font_hv",
	"draw_font_hv_blend", "draw_font_dark", "draw_font_hv_shadow", "draw_font_hv_full_shadow", "JE_textShade", "JE_outCharGlow",
	"text_glow in the story face",
};

// "A中" draws as "A" followed by "中" at A's advance, and 中's pixels take values A's do: the CJK glyph goes through the Latin loop.
static void fixture_i18n_wrapper_case(SDL_Surface *surface, unsigned wrapper, unsigned font)
{
	const RenderTarget target = render_target(surface);
	const size_t size = (size_t)target.physical_pitch * 200 * target.scale;
	Uint8 *together = malloc(size), *latin = malloc(size);
	if (!together || !latin) abort();
	const int x = 40, y = 60;
	render_fill(surface, 0, 0, 320, 200, 0x52);
	fixture_i18n_wrapper(surface, wrapper, x, y, "A中", font);
	memcpy(together, target.pixels, size);
	render_fill(surface, 0, 0, 320, 200, 0x52);
	fixture_i18n_wrapper(surface, wrapper, x, y, "A", font);
	memcpy(latin, target.pixels, size);
	fixture_i18n_wrapper(surface, wrapper, x + JE_textWidth("A", font), y, "中", font);
	bool latin_values[256] = { false };
	unsigned cjk_pixels = 0;
	for (size_t i = 0; i < size; ++i)
	{
		if (latin[i] != 0x52) latin_values[latin[i]] = true;
		if (target.pixels[i] != together[i]) abort();
	}
	for (size_t i = 0; i < size; ++i)
		if (target.pixels[i] != latin[i] && (++cjk_pixels, !latin_values[target.pixels[i]])) abort();
	if (!cjk_pixels) abort();
	dev_harness_frame(surface);
	SDL_Log("i18n font: %s font=%u: 中 composes like A, %u pixels\n", fixture_i18n_wrapper_names[wrapper], font, cjk_pixels);
	free(together);
	free(latin);
}

static void fixture_i18n_font(void)
{
	SDL_Surface *surface = render_create_target(320, 200, 2);
	fixture_surface = surface;
	VGAScreen = VGAScreenSeg = surface;
	// Metrics: the tiny face's 8x8 cells at density 2, the normal face's 12x10 at density 1 with the hand-drawn 中文
	// 13 wide and other glyphs 10, the story face's 10x9 at density 1 with the tiny font's Latin; CP437 text never takes a CJK glyph.
	Glyph tiny, normal, glyph;
	if (!font_glyph(FACE_TINY, 0x4e2d, &tiny) || tiny.advance != 6 || tiny.image->width != 16 || tiny.image->height != 16 ||
	    !tiny.image->hd_pixels || !tiny.image->content_override ||
	    !font_glyph(FACE_NORMAL, 0x4e2d, &normal) || normal.advance != 13 || normal.image->width != 24 || normal.image->height != 20 ||
	    normal.image->hd_pixels || font_glyph(FACE_LARGE, 0x4e2d, &glyph) || font_glyph(FACE_TINY, '~', &glyph) ||
	    JE_textWidth("中文", TINY_FONT) != 12 || JE_textWidth("中文", SMALL_FONT_SHAPES) != 26 || JE_textWidth("资料", SMALL_FONT_SHAPES) != 20 ||
	    JE_textWidth("A中", SMALL_FONT_SHAPES) != JE_textWidth("A", SMALL_FONT_SHAPES) + 13 ||
	    !font_glyph(FACE_STORY, 0x4e2d, &glyph) || glyph.advance != 10 || glyph.image->width != 20 || glyph.image->height != 18 ||
	    glyph.image->hd_pixels || !font_glyph(FACE_STORY, 'A', &glyph) || !font_glyph(FACE_TINY, 'A', &tiny) || glyph.image != tiny.image ||
	    !font_glyph(FACE_TINY, 0x4e2d, &tiny) || text_width("中文", FACE_STORY, &(TextStyle){ 0 }) != 20 ||
	    !text_supported("中文", FACE_NORMAL) || !text_supported("中文", FACE_TINY) || !text_supported("中文", FACE_STORY) || text_supported("中文", FACE_LARGE) ||
	    text_supported("\xf4\x8f\xbf\xbf", FACE_TINY) || text_supported("\xf8", FACE_TINY) ||
	    JE_textWidth("\xf8", TINY_FONT) != 0 || JE_textWidth("\xc2\xb0", TINY_FONT) <= 0) abort();
	// The ramp gives v1.0's hand-drawn 中 exactly and 文 but for its six anti-aliased pixels; the face ships both as drawn.
	for (unsigned g = 0; g < COUNTOF(fixture_v1_menu_glyphs); ++g)
	{
		Uint8 ink[120], drawn[120], lit[120];
		for (int i = 0; i < 120; ++i)
		{
			const char c = fixture_v1_menu_glyphs[g][i / 12][i % 12];
			ink[i] = c != '.';
			drawn[i] = c == '.' ? 0 : (Uint8)(c <= '9' ? c - '0' : c - 'a' + 10);
		}
		fixture_ramp(ink, 12, 10, lit);
		unsigned differences = 0;
		for (int i = 0; i < 120; ++i) differences += drawn[i] != lit[i];
		if (differences != (g ? 6u : 0u) || !font_glyph(FACE_NORMAL, g ? 0x6587 : 0x4e2d, &normal)) abort();
		for (int i = 0; i < 120; ++i)
			if ((normal.image->coverage[(i / 12) * 48 + (i % 12) * 2] ? normal.image->pixels[(i / 12) * 48 + (i % 12) * 2] : 0) != drawn[i]) abort();
	}
	// Other shipped glyphs: the normal face lit by the ramp, the tiny face's ink at 7 with its logical plane sampled from the
	// cell, the story face's ink at 7.
	unsigned checked = 0;
	for (const char *p = "资料舰长日志，。！？“”…"; *p; ++checked)
	{
		uint32_t codepoint;
		if (!i18n_utf8_next(&p, &codepoint) || !font_glyph(FACE_NORMAL, codepoint, &normal) || !font_glyph(FACE_TINY, codepoint, &tiny) ||
		    !font_glyph(FACE_STORY, codepoint, &glyph)) abort();
		for (int i = 0; i < glyph.image->width * glyph.image->height; ++i)
			if (glyph.image->coverage[i] && glyph.image->pixels[i] != 7) abort();
		const RenderImage *image = normal.image;
		Uint8 ink[120], lit[120];
		for (int i = 0; i < 120; ++i) ink[i] = image->coverage[(i / 12) * 48 + (i % 12) * 2] != 0;
		fixture_ramp(ink, 12, 10, lit);
		for (int i = 0; i < 120; ++i)
			if (ink[i] && image->pixels[(i / 12) * 48 + (i % 12) * 2] != lit[i]) abort();
		// Both tiny planes are 16x16 physical: the logical plane repeats each cell's top-left sample.
		image = tiny.image;
		for (int i = 0; i < 256; ++i)
			if ((image->hd_coverage[i] && image->hd_pixels[i] != 7) ||
			    (image->coverage[i] != 0) != (image->hd_coverage[((i / 16) & ~1) * 16 + ((i % 16) & ~1)] != 0)) abort();
	}
	SDL_Log("i18n font: metrics, the ramp against v1.0's 中文, the hand-drawn 中文 and %u other glyphs in each face pass\n", checked);
	// The 12 drawing wrappers on the normal and tiny faces; JE_textWidth is checked above.
	frameCountMax = 1;
	warningRed = useLastBank = levelWarningDisplay = ESCPressed = false;
	const bool virtual_clock = fast;
	fast = false;  // the glow's delay loop polls the clock, which the virtual clock only advances while waiting
	for (unsigned wrapper = 0; wrapper < COUNTOF(fixture_i18n_wrapper_names); ++wrapper)
	{
		const bool tiny_only = wrapper == 1 || wrapper >= 10;
		if (!tiny_only) fixture_i18n_wrapper_case(surface, wrapper, SMALL_FONT_SHAPES);
		fixture_i18n_wrapper_case(surface, wrapper, TINY_FONT);
	}
	fast = virtual_clock;
	// Edge clipping in each effect.
	for (unsigned i = 0; i < 4; ++i)
	{
		render_fill(surface, 0, 0, 320, 200, 0x52);
		for (unsigned font = SMALL_FONT_SHAPES; font <= TINY_FONT; ++font)
		{
			const int y = font == TINY_FONT ? 193 : 191;
			if (i < 2) (i ? draw_font_hv_blend : draw_font_hv)(surface, -3, font == TINY_FONT ? -2 : -4, "中文，！？", font, left_aligned, 7, -3);
			else draw_font_dark(surface, -3, font == TINY_FONT ? -2 : -4, "中文，！？", font, left_aligned, i == 3);
			if (i < 2) (i ? draw_font_hv_blend : draw_font_hv)(surface, 312, y, "中文", font, left_aligned, 15, 6);
			else draw_font_dark(surface, 312, y, "中文", font, left_aligned, i == 3);
		}
		dev_harness_frame(surface);
	}
	cjk_font_shutdown();
	SDL_Log("i18n font: 13 wrappers and the story glow draw CJK like Latin; clipping frames pass\n");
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
		FILE *file = pack_fopen_die(filename);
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
	// The glow's delay loop polls the clock, which the virtual clock only advances while waiting.
	const bool virtual_clock = fast;
	fast = false;
	text_glow(10, 10, "中文", FACE_STORY, 7);
	fast = virtual_clock;
	SDL_Log("i18n story: %u screens, %u translated blocks, %u original story lines\n", screens, translated, source_lines);
	cjk_font_shutdown();
	i18n_shutdown();
	exit(EXIT_SUCCESS);
}
