/* 
 * OpenTyrian: A modern cross-platform port of Tyrian
 * Copyright (C) 2007-2009  The OpenTyrian Development Team
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 */
#include "font.h"

#include "cjk_font.h"
#include "fonthand.h"
#include "i18n.h"
#include "sprite.h"

/**
 * \file font.c
 * \brief Text drawing routines.
 */

_Static_assert(FACE_LARGE == FONT_SHAPES && FACE_NORMAL == SMALL_FONT_SHAPES && FACE_TINY == TINY_FONT, "a face is its sprite table");

// Unicode of CP437 bytes 0x80-0xff; the bytes below are ASCII.
static const uint16_t cp437_high[128] =
{
	0x00c7, 0x00fc, 0x00e9, 0x00e2, 0x00e4, 0x00e0, 0x00e5, 0x00e7, 0x00ea, 0x00eb, 0x00e8, 0x00ef, 0x00ee, 0x00ec, 0x00c4, 0x00c5,
	0x00c9, 0x00e6, 0x00c6, 0x00f4, 0x00f6, 0x00f2, 0x00fb, 0x00f9, 0x00ff, 0x00d6, 0x00dc, 0x00a2, 0x00a3, 0x00a5, 0x20a7, 0x0192,
	0x00e1, 0x00ed, 0x00f3, 0x00fa, 0x00f1, 0x00d1, 0x00aa, 0x00ba, 0x00bf, 0x2310, 0x00ac, 0x00bd, 0x00bc, 0x00a1, 0x00ab, 0x00bb,
	0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556, 0x2555, 0x2563, 0x2551, 0x2557, 0x255d, 0x255c, 0x255b, 0x2510,
	0x2514, 0x2534, 0x252c, 0x251c, 0x2500, 0x253c, 0x255e, 0x255f, 0x255a, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256c, 0x2567,
	0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256b, 0x256a, 0x2518, 0x250c, 0x2588, 0x2584, 0x258c, 0x2590, 0x2580,
	0x03b1, 0x00df, 0x0393, 0x03c0, 0x03a3, 0x03c3, 0x00b5, 0x03c4, 0x03a6, 0x0398, 0x03a9, 0x03b4, 0x221e, 0x03c6, 0x03b5, 0x2229,
	0x2261, 0x00b1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00f7, 0x2248, 0x00b0, 0x2219, 0x00b7, 0x221a, 0x207f, 0x00b2, 0x25a0, 0x00a0,
};

TextCursor text_cursor(const char *text)
{
	const char *p = text;
	while (*p && (unsigned char)*p < 0x80)
		++p;
	bool utf8 = *p != '\0';
	uint32_t codepoint;
	while (utf8 && *p)
		utf8 = i18n_utf8_next(&p, &codepoint);
	return (TextCursor){ text, utf8 };
}

bool text_next(TextCursor *cursor, uint32_t *codepoint)
{
	const unsigned char byte = *cursor->next;
	if (byte == '\0')
		return false;
	if (cursor->utf8)
		return i18n_utf8_next(&cursor->next, codepoint);
	++cursor->next;
	*codepoint = byte < 0x80 ? byte : cp437_high[byte - 0x80];
	return true;
}

// Index of a code point's glyph in the font sprite tables, or -1 outside the font's repertoire.
static int latin_glyph(uint32_t codepoint)
{
	if (codepoint < 0x80)
		return font_ascii[codepoint];
	for (unsigned int i = 0; i < COUNTOF(cp437_high); ++i)
		if (cp437_high[i] == codepoint)
			return font_ascii[0x80 + i];
	return -1;
}

static bool sprite_glyph(FontFace face, uint32_t codepoint, Glyph *out)
{
	assert(face < FACE_COUNT);
	if (codepoint == ' ')
	{
		*out = (Glyph){ NULL, 6 };
		return true;
	}
	const unsigned int table = face == FACE_STORY ? TINY_FONT : face;
	const int id = latin_glyph(codepoint);
	if (id < 0 || !sprite_exists(table, id))
		return false;
	const Sprite *glyph = sprite(table, id);
	*out = (Glyph){ &glyph->image, glyph->width + 1 };
	return true;
}

bool font_glyph(FontFace face, uint32_t codepoint, Glyph *out)
{
	return sprite_glyph(face, codepoint, out) || (codepoint >= 0x80 && cjk_glyph(face, codepoint, out));
}

static bool cursor_glyph(const TextCursor *cursor, FontFace face, uint32_t codepoint, Glyph *out)
{
	return cursor->utf8 ? font_glyph(face, codepoint, out) : sprite_glyph(face, codepoint, out);
}

Glyph text_glyph(const TextCursor *cursor, FontFace face, uint32_t codepoint, const TextStyle *style)
{
	Glyph glyph;
	if (!cursor_glyph(cursor, face, codepoint, &glyph))
		glyph = (Glyph){ NULL, latin_glyph(codepoint) >= 0 ? style->missing_advance : 0 };
	return glyph;
}

bool text_supported(const char *text, FontFace face)
{
	Glyph glyph;
	uint32_t codepoint;
	for (TextCursor cursor = text_cursor(text); text_next(&cursor, &codepoint); )
		if (codepoint >= 0x80 && !cursor_glyph(&cursor, face, codepoint, &glyph))
			return false;
	return true;
}

int text_width(const char *text, FontFace face, const TextStyle *style)
{
	int width = 0;
	uint32_t codepoint;
	for (TextCursor cursor = text_cursor(text); text_next(&cursor, &codepoint); )
		if (codepoint != '~')
			width += text_glyph(&cursor, face, codepoint, style).advance;
	return width;
}

void text_draw(SDL_Surface *surface, int x, int y, const char *text, FontFace face, const TextStyle *style, Uint8 hue, int value)
{
	bool highlight = false;
	uint32_t codepoint;
	for (TextCursor cursor = text_cursor(text); text_next(&cursor, &codepoint); )
	{
		if (codepoint == '~')
		{
			highlight = !highlight;
			continue;
		}
		const Glyph glyph = text_glyph(&cursor, face, codepoint, style);
		if (glyph.image)
		{
			if (style->shadow)
				render_blit(surface, x + style->shadow, y + style->shadow, glyph.image, RENDER_DARK, 0, 0, false);
			render_blit(surface, x, y, glyph.image, style->effect, (Uint8)(hue << 4), (Sint8)(value + (highlight ? style->highlight : 0)), false);
		}
		x += glyph.advance;
	}
}

static int aligned_x(int x, const char *text, Font font, FontAlignment alignment)
{
	switch (alignment)
	{
	case left_aligned:
		return x;
	case centered:
		return x - JE_textWidth(text, font) / 2;
	case right_aligned:
		return x - JE_textWidth(text, font);
	}
	return x;
}

/**
 * \brief Draws text in a color specified by hue and value and with a drop
 *        shadow.
 * 
 * A '~' in the text is not drawn but instead toggles highlighting which
 * increases \c value by 4.
 * 
 * \li like JE_dString()                    if (black == false && shadow_dist == 2 && hue == 15)
 * \li like JE_textShade() with PART_SHADE  if (black == true && shadow_dist == 1)
 * \li like JE_outTextAndDarken()           if (black == false && shadow_dist == 1)
 * \li like JE_outTextAdjust() with shadow  if (black == false && shadow_dist == 2)
 * 
 * @param surface destination surface
 * @param x initial x-position in pixels; which direction(s) the text is drawn
 *        from this position depends on the alignment
 * @param y initial upper y-position in pixels
 * @param text text to be drawn
 * @param font style/size of text
 * @param alignment left_aligned, centered, or right_aligned
 * @param hue hue component of text color
 * @param value value component of text color
 * @param black if true the shadow is drawn as solid black, if false the shadow
 *        is drawn by darkening the pixels of the destination surface
 * @param shadow_dist distance in pixels that the shadow will be drawn away from
 *        the text. (This is added to both the x and y positions, so a value of
 *        1 causes the shadow to be drawn 1 pixel right and 1 pixel lower than
 *        the text.)
 */
void draw_font_hv_shadow(SDL_Surface *surface, int x, int y, const char *text, Font font, FontAlignment alignment, Uint8 hue, Sint8 value, bool black, int shadow_dist)
{
	draw_font_dark(surface, x + shadow_dist, y + shadow_dist, text, font, alignment, black);
	
	draw_font_hv(surface, x, y, text, font, alignment, hue, value);
}

/**
 * \brief Draws text in a color specified by hue and value and with a
 *        surrounding shadow.
 * 
 * A '~' in the text is not drawn but instead toggles highlighting which
 * increases \c value by 4.
 * 
 * \li like JE_textShade() with FULL_SHADE  if (black == true && shadow_dist == 1)
 * 
 * @param surface destination surface
 * @param x initial x-position in pixels; which direction(s) the text is drawn
 *        from this position depends on the alignment
 * @param y initial upper y-position in pixels
 * @param text text to be drawn
 * @param font style/size of text
 * @param alignment left_aligned, centered, or right_aligned
 * @param hue hue component of text color
 * @param value value component of text color
 * @param black if true the shadow is drawn as solid black, if false the shadow
 *        is drawn by darkening the pixels of the destination surface
 * @param shadow_dist distance in pixels that the shadows will be drawn away
 *        from the text. (This distance is separately added to and subtracted
 *        from the x position and y position, resulting in four shadows -- one
 *        in each cardinal direction.  If this shadow distance is small enough,
 *        this produces a shadow that outlines the text.)
 */
void draw_font_hv_full_shadow(SDL_Surface *surface, int x, int y, const char *text, Font font, FontAlignment alignment, Uint8 hue, Sint8 value, bool black, int shadow_dist)
{
	draw_font_dark(surface, x,               y - shadow_dist, text, font, alignment, black);
	draw_font_dark(surface, x + shadow_dist, y,               text, font, alignment, black);
	draw_font_dark(surface, x,               y + shadow_dist, text, font, alignment, black);
	draw_font_dark(surface, x - shadow_dist, y,               text, font, alignment, black);
	
	draw_font_hv(surface, x, y, text, font, alignment, hue, value);
}

/**
 * \brief Draws text in a color specified by hue and value.
 * 
 * A '~' in the text is not drawn but instead toggles highlighting which
 * increases \c value by 4.
 * 
 * \li like JE_outText() with (brightness >= 0)
 * \li like JE_outTextAdjust() without shadow
 * 
 * @param surface destination surface
 * @param x initial x-position in pixels; which direction(s) the text is drawn
 *        from this position depends on the alignment
 * @param y initial upper y-position in pixels
 * @param text text to be drawn
 * @param font style/size of text
 * @param alignment left_aligned, centered, or right_aligned
 * @param hue hue component of text color
 * @param value value component of text color
 */
void draw_font_hv(SDL_Surface *surface, int x, int y, const char *text, Font font, FontAlignment alignment, Uint8 hue, Sint8 value)
{
	x = aligned_x(x, text, font, alignment);

	static const TextStyle style = { .effect = RENDER_HV, .highlight = 4 };
	text_draw(surface, x, y, text, (FontFace)font, &style, hue, value);
}

/**
 * \brief Draws blended text in a color specified by hue and value.
 * 
 * Corresponds to blit_sprite_hv_blend()
 * 
 * \li like JE_outTextModify()
 * 
 * @param surface destination surface
 * @param x initial x-position in pixels; which direction(s) the text is drawn
 *        from this position depends on the alignment
 * @param y initial upper y-position in pixels
 * @param text text to be drawn
 * @param font style/size of text
 * @param alignment left_aligned, centered, or right_aligned
 * @param hue hue component of text color
 * @param value value component of text color
 */
void draw_font_hv_blend(SDL_Surface *surface, int x, int y, const char *text, Font font, FontAlignment alignment, Uint8 hue, Sint8 value)
{
	x = aligned_x(x, text, font, alignment);

	static const TextStyle style = { .effect = RENDER_HV_BLEND };
	text_draw(surface, x, y, text, (FontFace)font, &style, hue, value);
}

/**
 * \brief Draws darkened text.
 * 
 * Corresponds to blit_sprite_dark()
 * 
 * \li like JE_outText() with (brightness < 0)  if (black == true)
 * 
 * @param surface destination surface
 * @param x initial x-position in pixels; which direction(s) the text is drawn
 *        from this position depends on the alignment
 * @param y initial upper y-position in pixels
 * @param text text to be drawn
 * @param font style/size of text
 * @param alignment left_aligned, centered, or right_aligned
 * @param black if true text is drawn as solid black, if false text is drawn by
 *        darkening the pixels of the destination surface
 */
void draw_font_dark(SDL_Surface *surface, int x, int y, const char *text, Font font, FontAlignment alignment, bool black)
{
	x = aligned_x(x, text, font, alignment);

	static const TextStyle dark = { .effect = RENDER_DARK }, solid = { .effect = RENDER_BLACK };
	text_draw(surface, x, y, text, (FontFace)font, black ? &solid : &dark, 0, 0);
}
