#include "cjk_font.h"
#include "i18n.h"
#include "fonthand.h"
#include "sprite.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
	uint32_t codepoint;
	unsigned advance;
	RenderImage image, menu_image;
} Glyph;

static Glyph *glyphs;
static size_t glyph_count;
static bool loaded;

// The language picker's 中文 in the native menu font's style: 10 rows, 2-pixel strokes, brightness 13 under a lit top edge
typedef struct {
	uint32_t codepoint;
	const char *rows[10];
	RenderImage image;
} MenuGlyph;

static MenuGlyph menu_glyphs[] = {
	{ 0x4e2d, {  // 中
		".....fe.....",
		".....dd.....",
		"feeeeddfeeee",
		"dddddddddddd",
		"dd...dd...dd",
		"dd...dd...dd",
		"dddddddddddd",
		"dddddddddddd",
		".....dd.....",
		".....dd.....",
	}, { 0 } },
	{ 0x6587, {  // 文
		".....fe.....",
		".....dd.....",
		"feeeeddfeeee",
		"dddddddddddd",
		"..ddb...ddb.",
		"...ddb.ddb..",
		"....dddd....",
		"....dddd....",
		"..dddc.dddb.",
		"ddd......ddd",
	}, { 0 } },
};

static const RenderImage *menu_glyph(uint32_t codepoint, int *width)
{
	for (size_t i = 0; i < sizeof(menu_glyphs) / sizeof(*menu_glyphs); ++i)
	{
		MenuGlyph *glyph = &menu_glyphs[i];
		if (glyph->codepoint != codepoint) continue;
		const int w = (int)strlen(glyph->rows[0]);
		if (!glyph->image.lifetime)
		{
			Uint8 pixels[10 * 16], mask[10 * 16];
			for (int y = 0; y < 10; ++y)
				for (int x = 0; x < w; ++x)
				{
					const char c = glyph->rows[y][x];
					pixels[y * w + x] = c == '.' ? 0 : (Uint8)(c <= '9' ? c - '0' : c - 'a' + 10);
					mask[y * w + x] = c == '.' ? 0 : 255;
				}
			render_image_init(&glyph->image, w, 10, pixels, mask);
		}
		*width = w;
		return &glyph->image;
	}
	return NULL;
}

void cjk_font_shutdown(void)
{
	for (size_t i = 0; i < glyph_count; ++i)
	{
		render_image_free(&glyphs[i].image);
		render_image_free(&glyphs[i].menu_image);
	}
	for (size_t i = 0; i < sizeof(menu_glyphs) / sizeof(*menu_glyphs); ++i)
		render_image_free(&menu_glyphs[i].image);
	free(glyphs);
	glyphs = NULL;
	glyph_count = 0;
	loaded = false;
}

static uint32_t read_le32(const Uint8 *p)
{
	return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void load_font(void)
{
	loaded = true;
	FILE *file = i18n_open_asset("story-font.bin");
	if (!file) return;
	Uint8 header[12], record[264];
	bool ok = fread(header, 1, sizeof(header), file) == sizeof(header) && !memcmp(header, "OTYRFNT1", 8);
	uint32_t count = ok ? read_le32(header + 8) : 0;
	if (!count || count > 65536) ok = false;
	glyphs = ok ? calloc(count, sizeof(*glyphs)) : NULL;
	if (!glyphs) ok = false;
	for (uint32_t i = 0; ok && i < count; ++i)
	{
		ok = fread(record, 1, sizeof(record), file) == sizeof(record);
		if (!ok) break;
		uint32_t cp = read_le32(record);
		if (cp < 32 || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff) ||
		    (i && cp <= glyphs[i - 1].codepoint) || !record[4] || record[4] > 8 ||
		    record[5] || record[6] || record[7]) { ok = false; break; }
		for (unsigned j = 8; j < sizeof(record); ++j)
			if (record[j] != 0 && record[j] != 8) ok = false;
		if (!ok) break;
		Glyph *glyph = &glyphs[glyph_count++];
		glyph->codepoint = cp;
		glyph->advance = record[4];
		Uint8 nearest[64], mask[64];
		for (int y = 0; y < 8; ++y)
			for (int x = 0; x < 8; ++x)
			{
				nearest[y * 8 + x] = record[8 + y * 32 + x * 2];
				mask[y * 8 + x] = nearest[y * 8 + x] ? 255 : 0;
			}
		render_image_init(&glyph->image, 8, 8, nearest, mask);
		glyph->image.hd_pixels = malloc(512);
		if (!glyph->image.hd_pixels) abort();
		glyph->image.hd_coverage = glyph->image.hd_pixels + 256;
		memcpy(glyph->image.hd_pixels, record + 8, 256);
		for (int j = 0; j < 256; ++j) glyph->image.hd_coverage[j] = record[8 + j] ? 255 : 0;
		glyph->image.content_override = true;
	}
	ok &= fgetc(file) == EOF && !ferror(file);
	fclose(file);
	if (!ok)
	{
		fprintf(stderr, "i18n: invalid story-font.bin; using English\n");
		cjk_font_shutdown();
		loaded = true;
	}
}

static Glyph *find_glyph(uint32_t codepoint)
{
	if (!loaded) load_font();
	size_t left = 0, right = glyph_count;
	while (left < right)
	{
		size_t middle = left + (right - left) / 2;
		if (glyphs[middle].codepoint < codepoint) left = middle + 1;
		else right = middle;
	}
	return left < glyph_count && glyphs[left].codepoint == codepoint ? &glyphs[left] : NULL;
}

bool cjk_font_supports(const char *text)
{
	uint32_t cp;
	while (*text)
	{
		if (!i18n_utf8_next(&text, &cp)) return false;
		if (cp >= 128 && !find_glyph(cp)) return false;
	}
	return true;
}

bool cjk_font_handles(const char *text)
{
	const char *p = text;
	while (*p && (unsigned char)*p < 128) ++p;
	return *p && cjk_font_supports(text);
}

int cjk_font_advance(uint32_t cp, unsigned font)
{
	if (cp == '~') return 0;
	if (cp == ' ') return 6;
	if (cp < 128)
	{
		int id = font_ascii[cp];
		return id >= 0 && sprite_exists(font, id) ? sprite(font, id)->width + 1 : 0;
	}
	int width;
	if (font == SMALL_FONT_SHAPES && menu_glyph(cp, &width)) return width + 1;
	const Glyph *glyph = find_glyph(cp);
	return glyph ? glyph->advance * (font == SMALL_FONT_SHAPES ? 2 : 1) : 0;
}

int cjk_font_width(const char *text, unsigned font)
{
	uint32_t cp;
	int width = 0;
	while (i18n_utf8_next(&text, &cp)) width += cjk_font_advance(cp, font);
	return width;
}

void cjk_font_draw(SDL_Surface *surface, int x, int y, const char *text, unsigned font, RenderEffect effect, Uint8 hue, int value)
{
	uint32_t cp;
	bool highlight = false;
	while (i18n_utf8_next(&text, &cp))
	{
		if (cp == '~') { highlight = !highlight; continue; }
		const RenderImage *image = NULL;
		if (cp < 128)
		{
			int id = font_ascii[cp];
			if (id >= 0 && sprite_exists(font, id)) image = &sprite(font, id)->image;
		}
		else
		{
			Glyph *glyph = find_glyph(cp);
			int width;
			if (glyph && font == SMALL_FONT_SHAPES) image = menu_glyph(cp, &width);
			if (glyph && !image)
			{
				image = &glyph->image;
				if (font == SMALL_FONT_SHAPES)
				{
					// Menu glyphs expand the native story plane by nearest neighbour.
					if (!glyph->menu_image.lifetime)
						render_image_init(&glyph->menu_image, 16, 16, glyph->image.hd_pixels, glyph->image.hd_coverage);
					image = &glyph->menu_image;
				}
			}
		}
		if (image) render_blit(surface, x, y, image, effect, hue << 4, value + (highlight ? 4 : 0), true);
		x += cjk_font_advance(cp, font);
	}
}
