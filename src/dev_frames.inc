// OPENTYRIAN_RASTER_TEST=frames: framed classic screens in the wide view. For every picture it checks the frame the
// contract assigns, that a fade to black keeps the outgoing frame until an upload toward a palette, that the canvas shows
// the screen byte for byte at (32, 8) with the frame's pieces or index 0 around it, and that pointer clicks and motion at
// the window position of classic points arrive as those classic coordinates. OPENTYRIAN_FRAME_ART=0 expects no
// menu2046.hd2 (index-0 margins); the classic view presents the screen unframed.

static void frames_fail(const char *what, int a, int b)
{
	fprintf(stderr, "frames fixture: %s (%d, %d)\n", what, a, b);
	exit(EXIT_FAILURE);
}

static const char *frames_expected(unsigned int picture, char *buffer, size_t size)
{
	switch (picture)
	{
	case 1: return "menu_p0";
	case 2: return "title_p7";
	case 4: return "title_p8";
	case 3: case 6: return NULL;
	default: snprintf(buffer, size, "picture_p%u", pcxpal[picture - 1]); return buffer;
	}
}

static unsigned int frames_check_canvas(SDL_Surface *canvas, SDL_Surface *screen, bool framed)
{
	const RenderTarget c = render_target(canvas), s = render_target(screen);
	unsigned int margin = 0;
	for (int y = 0; y < c.height * c.scale; ++y)
		for (int x = 0; x < c.width * c.scale; ++x)
		{
			const Uint8 pixel = ((const Uint8 *)canvas->pixels)[y * canvas->pitch + x];
			const int sx = x - FRAMED_SCREEN_X * c.scale, sy = y - FRAMED_SCREEN_Y * c.scale;
			if (sx >= 0 && sy >= 0 && sx < s.width * s.scale && sy < s.height * s.scale)
			{
				if (pixel != ((const Uint8 *)screen->pixels)[sy * screen->pitch + sx])
					frames_fail("screen pixel differs inside the canvas", x, y);
			}
			else
				margin += pixel != 0;
		}
	if (!framed && margin)
		frames_fail("margins are not index 0", margin, 0);
	if (framed && !margin)
		frames_fail("frame pieces missing from the margins", 0, 0);
	return margin;
}

static void frames_pointer(int origin_x, int origin_y)
{
	unsigned int points = 0;
	for (int y = -8; y < 208; y += 9)
		for (int x = -32; x < 352; x += 11)
		{
			Sint32 wx = x + origin_x, wy = y + origin_y;
			if (wx < 0 || wy < 0 || wx >= render_context.ui_width || wy >= render_context.ui_height)
				continue;
			mapScreenPointToWindow(&wx, &wy);
			SDL_Event event = { 0 };
			event.type = SDL_EVENT_MOUSE_MOTION;
			event.motion.x = (float)wx;
			event.motion.y = (float)wy;
			SDL_PushEvent(&event);
			event = (SDL_Event){ 0 };
			event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
			event.button.button = SDL_BUTTON_LEFT;
			event.button.down = true;
			event.button.x = (float)wx;
			event.button.y = (float)wy;
			SDL_PushEvent(&event);
			event.type = SDL_EVENT_MOUSE_BUTTON_UP;
			event.button.down = false;
			SDL_PushEvent(&event);
			service_SDL_events(true);
			if (mouse_x != x || mouse_y != y)
				frames_fail("pointer motion lands elsewhere", mouse_x - x, mouse_y - y);
			if (!newmouse || lastmouse_x != x || lastmouse_y != y)
				frames_fail("click lands elsewhere", lastmouse_x - x, lastmouse_y - y);
			++points;
		}
	if (points < 600)
		frames_fail("too few pointer points", points, 0);
}

static void fixture_frames(void)
{
	const char *expect = getenv("OPENTYRIAN_FRAME_ART");
	const bool art = !expect || atoi(expect);
	view_setting = VIEW_WIDE;
	if (!hud_art_ready())
		frames_fail("the wide view needs hud2046.hd2", 0, 0);
	if (menu_frames_art() != art)
		frames_fail("menu2046.hd2 availability differs from OPENTYRIAN_FRAME_ART", menu_frames_art(), art);
	unsigned int framed = 0;
	for (unsigned int n = 1; n <= PCX_NUM; ++n)
	{
		const char *before = menu_frames_shown();
		JE_loadPic(VGAScreen, n, false);
		fade_black(1);
		if (menu_frames_shown() != before)
			frames_fail("a fade to black switched the frame", (int)n, 0);
		set_palette(colors, 0, 255);
		char buffer[32];
		const char *expected = frames_expected(n, buffer, sizeof(buffer)), *shown = menu_frames_shown();
		if ((expected == NULL) != (shown == NULL) || (expected && strcmp(expected, shown)))
			frames_fail("wrong frame for picture", (int)n, 0);
		JE_showVGA();
		SDL_Surface *canvas = view_presented(VGAScreen);
		if (!menu_frames_canvas(canvas) || render_context.ui_width != WIDE_UI_WIDTH || render_context.ui_height != WIDE_UI_HEIGHT)
			frames_fail("a classic screen is not framed in the wide view", (int)n, render_context.ui_width);
		frames_check_canvas(canvas, VGAScreen, art && expected);
		framed += art && expected;
		frames_pointer(FRAMED_SCREEN_X, FRAMED_SCREEN_Y);
	}
	view_setting = VIEW_CLASSIC;
	JE_showVGA();
	if (view_presented(VGAScreen) != VGAScreen || render_context.ui_width != CLASSIC_UI_WIDTH)
		frames_fail("the classic view frames a screen", render_context.ui_width, 0);
	frames_pointer(0, 0);
	printf("frames fixture: %u pictures, %u framed (%s), screens byte-equal at (32, 8), pointer mapping in both views passes\n",
	       PCX_NUM, framed, art ? "menu2046.hd2" : "no menu2046.hd2, index-0 margins");
	exit(EXIT_SUCCESS);
}
