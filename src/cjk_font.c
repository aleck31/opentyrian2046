#include "cjk_font.h"
#include "i18n.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct
{
	uint32_t codepoint;
	int advance;
	RenderImage image;
} CjkGlyph;

// Each face's glyphs, sorted by code point.
static struct { CjkGlyph *glyphs; size_t count; } faces[FACE_COUNT];
static bool loaded;

void cjk_font_shutdown(void)
{
	for (unsigned int face = 0; face < FACE_COUNT; ++face)
	{
		for (size_t i = 0; i < faces[face].count; ++i)
			render_image_free(&faces[face].glyphs[i].image);
		free(faces[face].glyphs);
		faces[face].glyphs = NULL;
		faces[face].count = 0;
	}
	loaded = false;
}

static uint32_t read_le32(const Uint8 *p)
{
	return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// A cell holds physical pixels, 0 or 0x10 | brightness; density 2 cells also give the logical plane its top-left samples.
static void init_image(RenderImage *image, const Uint8 *cell, int density, int width, int height)
{
	const int logical_width = width / density, logical_height = height / density;
	Uint8 pixels[256], coverage[256];
	for (int y = 0; y < logical_height; ++y)
		for (int x = 0; x < logical_width; ++x)
		{
			const Uint8 byte = cell[y * density * width + x * density];
			pixels[y * logical_width + x] = byte & 0x0f;
			coverage[y * logical_width + x] = byte != 0;
		}
	render_image_init(image, logical_width, logical_height, pixels, coverage);
	if (density == 2)
	{
		const size_t count = (size_t)width * height;
		image->hd_pixels = malloc(2 * count);
		if (image->hd_pixels == NULL)
			abort();
		image->hd_coverage = image->hd_pixels + count;
		for (size_t i = 0; i < count; ++i)
		{
			image->hd_pixels[i] = cell[i] & 0x0f;
			image->hd_coverage[i] = cell[i] != 0;
		}
		// A font plane, drawn whatever the Art setting.
		image->content_override = true;
	}
}

static bool read_face(FILE *file, bool seen[FACE_COUNT])
{
	Uint8 header[8], record[8 + 256];
	if (fread(header, 1, sizeof(header), file) != sizeof(header))
		return false;
	const unsigned int face = header[0], density = header[1], width = header[2], height = header[3];
	const uint32_t count = read_le32(header + 4);
	if (face >= FACE_COUNT || seen[face] || (density != 1 && density != 2) || !width || !height ||
	    width % density || height % density || width * height > 256 || !count || count > 65536)
		return false;
	seen[face] = true;
	faces[face].glyphs = calloc(count, sizeof(*faces[face].glyphs));
	if (faces[face].glyphs == NULL)
		return false;
	const size_t size = 8 + width * height;
	for (uint32_t i = 0; i < count; ++i)
	{
		if (fread(record, 1, size, file) != size)
			return false;
		const uint32_t codepoint = read_le32(record);
		const unsigned int advance = record[4];
		if (codepoint < 0x80 || codepoint > 0x10ffff || (codepoint >= 0xd800 && codepoint <= 0xdfff) ||
		    (i && codepoint <= faces[face].glyphs[i - 1].codepoint) || !advance ||
		    record[5] || record[6] || record[7])
			return false;
		for (size_t j = 8; j < size; ++j)
			if (record[j] != 0 && (record[j] & 0xf0) != 0x10)
				return false;
		CjkGlyph *glyph = &faces[face].glyphs[faces[face].count++];
		glyph->codepoint = codepoint;
		glyph->advance = advance;
		init_image(&glyph->image, record + 8, density, width, height);
	}
	return true;
}

static void load_font(void)
{
	loaded = true;
	FILE *file = i18n_open_asset("story-font.bin");
	if (file == NULL)
		return;
	Uint8 header[12];
	bool ok = fread(header, 1, sizeof(header), file) == sizeof(header) && !memcmp(header, "OTYRFNT2", 8);
	const uint32_t count = ok ? read_le32(header + 8) : 0;
	ok &= count && count <= FACE_COUNT;
	bool seen[FACE_COUNT] = { false };
	for (uint32_t i = 0; ok && i < count; ++i)
		ok = read_face(file, seen);
	ok &= fgetc(file) == EOF && !ferror(file);
	fclose(file);
	if (!ok)
	{
		fprintf(stderr, "i18n: invalid story-font.bin; using English\n");
		cjk_font_shutdown();
		loaded = true;
	}
}

bool cjk_glyph(FontFace face, uint32_t codepoint, Glyph *out)
{
	if (!loaded)
		load_font();
	const CjkGlyph *glyphs = faces[face].glyphs;
	size_t left = 0, right = faces[face].count;
	while (left < right)
	{
		const size_t middle = left + (right - left) / 2;
		if (glyphs[middle].codepoint < codepoint)
			left = middle + 1;
		else
			right = middle;
	}
	if (left == faces[face].count || glyphs[left].codepoint != codepoint)
		return false;
	*out = (Glyph){ &glyphs[left].image, glyphs[left].advance };
	return true;
}
