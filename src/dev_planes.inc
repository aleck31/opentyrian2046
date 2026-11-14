/* OPENTYRIAN_RASTER_TEST=planes writes the planes of every image, as the engine binds them through the companions, to
 * OPENTYRIAN_DUMP, one sorted line each: "<pack entry> <group> <slot> <w>x<h> <flags> <classic> <hd>". Flags are A
 * (authored) and B (blank tile), or "-"; frame tables append /span/dx/dy. Classic and HD are SHA-1s of a physical plane
 * pair (indices, then coverage), or "-" for none. Each .shp entry adds "<entry> <group> count <n>", the slot count the
 * engine uses. planes-pack writes the same lines for every image the pack holds. */

static char **plane_lines;
static size_t plane_line_count, plane_line_capacity;

static void planes_add(const char *format, ...)
{
	char line[256];
	va_list arguments;
	va_start(arguments, format);
	vsnprintf(line, sizeof(line), format, arguments);
	va_end(arguments);
	if (plane_line_count == plane_line_capacity)
	{
		plane_line_capacity = plane_line_capacity ? 2 * plane_line_capacity : 4096;
		plane_lines = realloc(plane_lines, plane_line_capacity * sizeof(*plane_lines));
		if (!plane_lines) abort();
	}
	if (!(plane_lines[plane_line_count++] = strdup(line))) abort();
}

static void planes_hash(const Uint8 *pixels, const Uint8 *coverage, size_t count, char text[41])
{
	if (!pixels)
	{
		strcpy(text, "-");
		return;
	}
	Digest digest;
	Uint8 hash[20];
	digest_init(&digest, 160);
	digest_update(&digest, pixels, count);
	digest_update(&digest, coverage, count);
	digest_final(&digest, hash);
	digest_hex(hash, sizeof(hash), text);
}

static const char *planes_flags(bool authored, bool blank)
{
	return authored ? (blank ? "AB" : "A") : (blank ? "B" : "-");
}

// UI art and pickups carry no classic planes of their own (v1.0 gives them placeholders).
static void planes_image(const char *source, unsigned int group, unsigned int slot, const RenderImage *image, const char *flags, bool classic)
{
	const size_t count = (size_t)image->width * image->height;
	char a[41], b[41];
	planes_hash(classic ? image->pixels : NULL, image->coverage, count, a);
	planes_hash(image->hd_pixels, image->hd_coverage, count, b);
	planes_add("%s %02u %03u %ux%u %s %s %s", source, group, slot, image->width / 2, image->height / 2, flags, a, b);
}

// The top-left cells of the 2x2 ship frames whose four cells v1.0 overrides: Dragonwing, Silver Ship, Stalker, Talon.
static const unsigned int planes_ship_frames[] = {
	9, 11, 13, 15, 17, 47, 49, 51, 53, 55, 77, 79, 81, 83, 85, 191, 193, 195, 197, 199, 229, 231, 233, 235, 237
};

// A frame is the four cells blit_sprite2x2 draws (slot, +1, +19, +20), each with the planes it selects when authored.
static void planes_ship_frame(const char *source, unsigned int slot)
{
	enum { W = 48, H = 56 };
	static Uint8 classic[2 * W * H], hd[2 * W * H];
	const unsigned int quadrant[] = { 0, 1, 19, 20 };
	unsigned int authored = 0;
	bool any_hd = false;
	for (unsigned int q = 0; q < 4; ++q)
	{
		const unsigned int index = slot + quadrant[q];
		if (index > spriteSheet9.count) abort();
		const RenderImage *cell = &spriteSheet9.images[index - 1];
		authored += cell->content_override;
		any_hd |= cell->hd_pixels != NULL;
		for (int y = 0; y < 28; ++y)
			for (int x = 0; x < 24; ++x)
			{
				const size_t i = y * 24 + x, o = ((q >> 1) * 28 + y) * W + (q & 1) * 24 + x;
				classic[o] = cell->pixels[i];
				classic[W * H + o] = cell->coverage[i];
				hd[o] = cell->hd_pixels ? cell->hd_pixels[i] : cell->pixels[i];
				hd[W * H + o] = cell->hd_pixels ? cell->hd_coverage[i] : cell->coverage[i] ? 255 : 0;
			}
	}
	char a[41], b[41];
	planes_hash(classic, classic + W * H, W * H, a);
	planes_hash(any_hd ? hd : NULL, hd + W * H, W * H, b);
	planes_add("%s %02u %03u 24x28 %s/2/0/0 %s %s", source, 0, slot, authored == 4 ? "A" : authored ? "M" : "-", a, b);
}

static void planes_main_shapes(const char *file)
{
	char source[64], frames[64];
	snprintf(source, sizeof(source), "img/%s", file);
	snprintf(frames, sizeof(frames), "frames/ships.%.*s", (int)(strlen(file) - 4), file);
	free_main_shape_tables();
	JE_loadMainShapeTables(file);
	for (unsigned int table = 0; table < 7; ++table)
	{
		planes_add("%s %02u count %u", source, table, sprite_table[table].count);
		for (unsigned int slot = 0; slot < sprite_table[table].count; ++slot)
			if (sprite_exists(table, slot))
			{
				const RenderImage *image = &sprite(table, slot)->image;
				planes_image(source, table, slot, image, planes_flags(image->content_override, false), true);
			}
	}
	const Sprite2_array *sheets[] = { &spriteSheet8, &spriteSheet9, &spriteSheet10, &spriteSheet11, &spriteSheet12, &spriteSheetT2000 };
	for (unsigned int block = 0; block < COUNTOF(sheets); ++block)
	{
		planes_add("%s %02u count %u", source, block + 7, sheets[block]->count);
		for (unsigned int slot = 1; slot <= sheets[block]->count; ++slot)
		{
			const RenderImage *image = &sheets[block]->images[slot - 1];
			planes_image(source, block + 7, slot, image, planes_flags(image->content_override, false), true);
		}
	}
	for (unsigned int i = 0; i < COUNTOF(planes_ship_frames); ++i)
		planes_ship_frame(frames, planes_ship_frames[i]);
}

static void planes_tiles(char bank)
{
	char name[32], source[48];
	snprintf(name, sizeof(name), "shapes%c.dat", bank);
	snprintf(source, sizeof(source), "img/%s", name);
	FILE *file = pack_fopen_die(name);
	HDBank *companion = hd_bank_open(NULL, name, 3);
	for (unsigned int tile = 0; tile < 600; ++tile)
	{
		Uint8 pixels[24 * 28] = { 0 }, coverage[24 * 28];
		bool blank;
		fread_bool_die(&blank, file);
		if (!blank)
			fread_u8_die(pixels, sizeof(pixels), file);
		for (unsigned int i = 0; i < sizeof(coverage); ++i)
			coverage[i] = pixels[i] != 0;
		RenderImage image = { 0 };
		render_image_init(&image, 24, 28, pixels, coverage);
		hd_bank_apply(companion, 0, tile, &image);
		planes_image(source, 0, tile, &image, planes_flags(image.content_override, blank), true);
		render_image_free(&image);
	}
	hd_bank_close(companion);
	efclose(file);
}

static const char *planes_ui_source;

static void planes_ui_piece(unsigned int block, unsigned int slot, const RenderImage *image)
{
	planes_image(planes_ui_source, block, slot, image, "A", false);
}

static void planes_pickup(unsigned int slot, bool large, const RenderImage *image)
{
	planes_image("frames/pickups", 0, slot, image, large ? "-/2/-6/-7" : "-/1/-6/-7", false);
}

static int planes_compare(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

static void planes_finish(void)
{
	qsort(plane_lines, plane_line_count, sizeof(*plane_lines), planes_compare);
	for (size_t i = 0; i < plane_line_count; ++i)
		fprintf(dump, "%s\n", plane_lines[i]);
	if (fclose(dump)) exit(EXIT_FAILURE);
	printf("planes: %zu lines\n", plane_line_count);
	exit(EXIT_SUCCESS);
}

static void fixture_planes(void)
{
	if (!dump) input_fail("the planes fixture writes to OPENTYRIAN_DUMP");
	planes_main_shapes("tyrian.shp");
	planes_main_shapes("tyrianc.shp");
	for (const char *bank = "#$%'(0123456789@^abcdefghijklmnoprstuv~"; *bank; ++bank)
	{
		char source[32];
		snprintf(source, sizeof(source), "img/newsh%c.shp", *bank);
		Sprite2_array sheet = { 0 };
		JE_loadCompShapes(&sheet, *bank);
		planes_add("%s %02u count %u", source, 0, sheet.count);
		for (unsigned int slot = 1; slot <= sheet.count; ++slot)
			planes_image(source, 0, slot, &sheet.images[slot - 1], planes_flags(sheet.images[slot - 1].content_override, false), true);
		free_sprite2s(&sheet);
	}
	for (const char *bank = ")wxyz"; *bank; ++bank)
		planes_tiles(*bank);
	for (unsigned int number = 1; number <= PCX_NUM; ++number)
	{
		char source[32];
		snprintf(source, sizeof(source), "img/tyrian.pic#%u", number);
		const RenderImage *image = picture_image(number);
		planes_image(source, 0, number, image, planes_flags(image->content_override, false), true);
	}
	planes_ui_source = "ui/hud2046";
	hud_art_each(planes_ui_piece);
	planes_ui_source = "ui/menu2046";
	menu_frames_each(planes_ui_piece);
	pickup_art_each(planes_pickup);
	planes_finish();
}

static void fixture_planes_pack(void)
{
	if (!dump) input_fail("the planes fixture writes to OPENTYRIAN_DUMP");
	const char *name;
	unsigned int kind;
	for (unsigned int entry = 0; pack_entry(entry, &name, &kind); ++entry)
	{
		PackBank bank;
		if (kind != PACK_IMAGES)
			continue;
		if (!pack_bank(name, &bank)) abort();
		const size_t length = strlen(name);
		if (length > 4 && !strcmp(name + length - 4, ".shp"))
			for (unsigned int group = 0; group < bank.groups; ++group)
				planes_add("%s %02u count %u", name, group, pack_bank_slots(&bank, group));
		for (unsigned int i = 0; i < bank.records; ++i)
		{
			PackImage record;
			RenderImage image = { 0 };
			char flags[32];
			pack_image_at(&bank, i, &record);
			PackImage found;
			if (!pack_image(&bank, record.group, record.slot, &found) || found.classic != record.classic || found.hd != record.hd || found.flags != record.flags)
				abort();
			pack_image_bind(&image, &bank, &record);
			const char *base = planes_flags(record.flags & PACK_AUTHORED, record.flags & PACK_BLANK);
			if (!strncmp(name, "frames/", 7))
				snprintf(flags, sizeof(flags), "%s/%u/%d/%d", base, record.span, record.dx, record.dy);
			else
				snprintf(flags, sizeof(flags), "%s", base);
			planes_image(name, record.group, record.slot, &image, flags, record.flags & PACK_CLASSIC);
			render_image_free(&image);
		}
	}
	planes_finish();
}
