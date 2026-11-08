#if defined(WITH_SDL3) && SDL_VERSION_ATLEAST(3, 4, 0)
#include "digest.h"

static SDL_Surface *palette_readback(SDL_Texture *texture, SDL_Surface *canvas, SDL_Palette *palette, SDL_ScaleMode mode)
{
	upload_canvas(canvas, texture, palette);
	if (!SDL_SetTextureScaleMode(texture, mode)) abort();
	SDL_Rect rect;
	SDL_Texture *saved_texture = main_window_texture;
	main_window_texture = texture;
	calc_dst_render_rect(canvas, &rect);
	main_window_texture = saved_texture;
	SDL_FRect output = { rect.x, rect.y, rect.w, rect.h };
	SDL_SetRenderDrawColor(main_window_renderer, 0, 0, 0, 255);
	SDL_RenderClear(main_window_renderer);
	if (!SDL_RenderTexture(main_window_renderer, texture, NULL, &output)) abort();
	SDL_Surface *readback = SDL_RenderReadPixels(main_window_renderer, NULL);
	if (!readback) abort();
	SDL_Surface *rgba = SDL_ConvertSurface(readback, SDL_PIXELFORMAT_RGB24);
	SDL_DestroySurface(readback);
	if (!rgba || rgba->w != 1920 || rgba->h != 1080) abort();
	return rgba;
}

static void palette_output_hash(SDL_Surface *surface, char hex[65])
{
	Digest digest;
	unsigned char bytes[32];
	digest_init(&digest, 256);
	for (int y = 0; y < surface->h; ++y)
		digest_update(&digest, (Uint8 *)surface->pixels + y * surface->pitch, surface->w * 3);
	digest_final(&digest, bytes);
	digest_hex(bytes, sizeof(bytes), hex);
}

static void test_palette_upload(void)
{
	const char *path = getenv("OPENTYRIAN_PALETTE_TEST");
	FILE *report = fopen(path, "wb");
	if (!report) abort();
	SDL_Log("Palette renderer: %s, SDL %d", SDL_GetRendererName(main_window_renderer), SDL_GetVersion());
	SDL_SetWindowMinimumSize(main_window, 1, 1);
#if defined(ANDROID) || defined(__ANDROID__)
	SDL_SetWindowFullscreen(main_window, true);
#endif
	video_harness_window_size(1920, 1080);
	SDL_PumpEvents();
	fprintf(report, "OTYRPALETTE1 1920 1080\n");
	const SDL_ScaleMode modes[] = { SDL_SCALEMODE_NEAREST, SDL_SCALEMODE_LINEAR, SDL_SCALEMODE_PIXELART };
	const char *names[] = { "nearest", "linear", "pixelart" };
	unsigned comparisons = 0;
	Uint64 total_different = 0;
	scaling_mode = SCALE_INTEGER;
	for (unsigned view = 0; view < 2; ++view)
	{
		int w = view ? WIDE_UI_WIDTH : CLASSIC_UI_WIDTH, h = view ? WIDE_UI_HEIGHT : CLASSIC_UI_HEIGHT;
		render_context.ui_width = w;
		render_context.ui_height = h;
		SDL_Surface *canvas = render_create_target(w, h, 2);
		for (int y = 0; y < canvas->h; ++y)
			for (int x = 0; x < canvas->w; ++x)
				((Uint8 *)canvas->pixels)[y * canvas->pitch + x] = (x * 17 + y * 29) & 255;
		SDL_Texture *rgb = SDL_CreateTexture(main_window_renderer, texture_rgb_format, SDL_TEXTUREACCESS_STREAMING, canvas->w, canvas->h);
		if (!rgb)
		{
			SDL_Log("Palette output fixture: %s", SDL_GetError());
			abort();
		}
		SDL_SetTextureBlendMode(rgb, SDL_BLENDMODE_NONE);
		for (unsigned fade = 0; fade < 4; ++fade)
		{
			Palette colors;
			for (unsigned i = 0; i < 256; ++i)
				colors[i] = (SDL_Color){ i * (3 - fade) / 3, (255 - i) * (3 - fade) / 3, ((i * 3) & 255) * (3 - fade) / 3, 255 };
			set_palette(colors, 0, 255);
			for (unsigned mode = 0; mode < COUNTOF(modes); ++mode)
			{
				SDL_Palette *saved_palette = texture_palette;
				const Uint32 saved_format = texture_format;
				const bool saved_linear = texture_linear;
				texture_palette = NULL;
				SDL_Texture *selected = create_output_texture(canvas->w, canvas->h, mode == 1);
				SDL_Palette *selected_palette = texture_palette;
				texture_palette = saved_palette;
				texture_format = saved_format;
				texture_linear = saved_linear;
				if (!selected || (mode == 1 ? selected_palette != NULL : selected_palette == NULL)) abort();
				SDL_Surface *a = palette_readback(rgb, canvas, NULL, modes[mode]);
				SDL_Surface *b = palette_readback(selected, canvas, selected_palette, modes[mode]);
				Uint64 different = 0;
				for (int y = 0; y < a->h; ++y)
					for (int x = 0; x < a->w; ++x)
						{
						Uint8 *pa = (Uint8 *)a->pixels + y * a->pitch + x * 3, *pb = (Uint8 *)b->pixels + y * b->pitch + x * 3;
						if (memcmp(pa, pb, 3))
						{
							if (different < 4) SDL_Log("Palette diff view=%u mode=%s fade=%u at %d,%d: %u,%u,%u / %u,%u,%u", view, names[mode], fade, x, y, pa[0],pa[1],pa[2],pb[0],pb[1],pb[2]);
							++different;
						}
					}
				char rgb_hash[65], indexed_hash[65];
				palette_output_hash(a, rgb_hash);
				palette_output_hash(b, indexed_hash);
				fprintf(report, "P %s %s %u %llu %s %s\n", view ? "wide" : "classic", names[mode], fade,
				        (unsigned long long)different, rgb_hash, indexed_hash);
				fflush(report);
				SDL_DestroySurface(a);
				SDL_DestroySurface(b);
				SDL_DestroyTexture(selected);
				SDL_DestroyPalette(selected_palette);
				++comparisons;
				total_different += different;
			}
		}
		SDL_DestroyTexture(rgb);
		SDL_DestroySurface(canvas);
	}
	fprintf(report, "E %u %llu\n", comparisons, (unsigned long long)total_different);
	fclose(report);
	SDL_Log("Palette output fixture: %u comparisons, %llu differing 1080p pixels", comparisons, (unsigned long long)total_different);
	exit(total_different ? EXIT_FAILURE : EXIT_SUCCESS);
}
#endif
