// OPENTYRIAN_RASTER_TEST=frame-art: every ship frame through each blit_sprite2x2 variant and every pickup piece with
// each effect the game uses, clipped and unclipped, at positions around every edge of the surface.

static const int frame_art_xs[] = { -30, -23, -12, -1, 0, 1, 150, 295, 296, 297, 308, 319, 330 };
static const int frame_art_ys[] = { -40, -27, -14, -1, 0, 1, 90, 171, 172, 173, 186, 199, 210 };
static const unsigned int frame_art_ships[] = {
	9, 11, 13, 15, 17, 47, 49, 51, 53, 55, 77, 79, 81, 83, 85, 191, 193, 195, 197, 199, 229, 231, 233, 235, 237
};

// The piece the game draws for spriteSheet11 frame `slot` and where it goes relative to the cell's top-left.
static const RenderImage *frame_art_pickup(unsigned int slot, bool *large, int *dx, int *dy)
{
	const SpriteFrame *frame = sprite_frame(&pickupFrames, slot, 1);
	if (!frame)
		frame = sprite_frame(&pickupFrames, slot, 2);
	if (!frame)
		return NULL;
	*large = frame->span == 2;
	*dx = frame->dx;
	*dy = frame->dy;
	return &frame->image;
}

static void fixture_frame_art(SDL_Surface *surface, int scale)
{
	const char *variants[] = { "tyrian.shp", "tyrianc.shp" };
	for (unsigned int v = 0; v < COUNTOF(variants); ++v)
	{
		free_main_shape_tables();
		JE_loadMainShapeTables(variants[v]);
		for (unsigned int s = 0; s < COUNTOF(frame_art_ships); ++s)
			for (unsigned int mode = 0; mode < 6; ++mode)
			{
				fixture_background(surface, scale);
				const unsigned int slot = frame_art_ships[s];
				for (unsigned int i = 0; i < COUNTOF(frame_art_xs); ++i)
					for (unsigned int j = 0; j < COUNTOF(frame_art_ys); ++j)
					{
						const int x = frame_art_xs[i], y = frame_art_ys[j];
						const Uint8 filter = ((i + j) % 16) << 4;
						switch (mode)
						{
						case 0: blit_sprite2x2(surface, x, y, spriteSheet9, slot); break;
						case 1: blit_sprite2x2_clip(surface, x, y, spriteSheet9, slot); break;
						case 2: blit_sprite2x2_blend(surface, x, y, spriteSheet9, slot); break;
						case 3: blit_sprite2x2_darken(surface, x, y, spriteSheet9, slot); break;
						case 4: blit_sprite2x2_filter(surface, x, y, spriteSheet9, slot, filter); break;
						case 5: blit_sprite2x2_filter_clip(surface, x, y, spriteSheet9, slot, filter); break;
						}
					}
				dev_harness_frame(surface);
			}
	}
	unsigned int pieces = 0;
	for (unsigned int slot = 1; slot <= spriteSheet11.count; ++slot)
	{
		bool large;
		int dx, dy;
		const RenderImage *piece = frame_art_pickup(slot, &large, &dx, &dy);
		if (!piece)
			continue;
		++pieces;
		static const RenderEffect effects[] = { RENDER_COPY, RENDER_FILTER, RENDER_SHADE, RENDER_BLEND, RENDER_DARK };
		for (unsigned int e = 0; e < COUNTOF(effects); ++e)
			for (int clip = 0; clip < 2; ++clip)
			{
				fixture_background(surface, scale);
				for (unsigned int i = 0; i < COUNTOF(frame_art_xs); ++i)
					for (unsigned int j = 0; j < COUNTOF(frame_art_ys); ++j)
						render_blit(surface, frame_art_xs[i] + dx, frame_art_ys[j] + dy, piece, effects[e],
						            ((i + j) % 16) << 4, -(Sint8)((i + j) % 5), clip);
				dev_harness_frame(surface);
			}
	}
	if (pieces != 67)
		abort();
}
