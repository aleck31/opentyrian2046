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
