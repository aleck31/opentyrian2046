#include "cjk_layout.h"
#include "cjk_font.h"
#include "i18n.h"
#include "fonthand.h"
#include "sprite.h"
#include "mainint.h"
#include "keyboard.h"
#include "network.h"
#include "nortsong.h"
#include "nortvars.h"
#include "helptext.h"
#include "video.h"
#include "varz.h"

#include <stdlib.h>
#include <string.h>

void cjk_out_char_glow(int x, int y, const char *text)
{
	Uint8 bank = warningRed ? 7 : (useLastBank ? 15 : 14);
	if (!*text) return;
	setDelay2(1);
	if (!frameCountMax)
	{
		JE_textShade(VGAScreen, x, y, text, bank, 0, PART_SHADE);
		JE_showVGA();
		return;
	}
	struct { char text[5]; int x, value, direction, highlight; } letters[1024];
	unsigned count = 0;
	bool highlight = false;
	while (*text && count < COUNTOF(letters))
	{
		const char *start = text;
		uint32_t cp;
		if (!i18n_utf8_next(&text, &cp)) return;
		if (cp == '~') { highlight = !highlight; continue; }
		size_t bytes = text - start;
		memcpy(letters[count].text, start, bytes);
		letters[count].text[bytes] = '\0';
		letters[count].x = x;
		letters[count].value = -8;
		letters[count].direction = 1;
		letters[count].highlight = highlight ? 4 : 0;
		x += cjk_font_advance(cp, TINY_FONT);
		++count;
	}
	for (unsigned loc = 0; loc < count + 28 && !ESCPressed; ++loc)
	{
		setDelay(frameCountMax);
		NETWORK_KEEP_ALIVE();
		for (unsigned z = loc >= 28 ? loc - 28 : 0; z <= loc && z < count; ++z)
		{
			cjk_font_draw(VGAScreen, letters[z].x, y, letters[z].text, TINY_FONT, RENDER_HV, bank, letters[z].value + letters[z].highlight);
			letters[z].value += letters[z].direction;
			if (letters[z].value > 9) letters[z].direction = -1;
		}
		if (loc >= 28 && loc - 28 < count)
			cjk_font_draw(VGAScreen, letters[loc - 28].x + 1, y + 1, letters[loc - 28].text, TINY_FONT, RENDER_BLACK, 0, 0);
		if (JE_anyButton()) frameCountMax = 0;
		if (levelWarningDisplay) JE_updateWarning(VGAScreen);
		wait_delay();
		JE_showVGA();
	}
}

void cjk_story_display(void)
{
	char (*rows)[1030] = NULL;
	size_t count = 0;
	for (unsigned i = 0; i < levelWarningLines && i < COUNTOF(levelWarningText); ++i)
	{
		const char *cursor = levelWarningText[i];
		bool highlight = false;
		do
		{
			void *grown = realloc(rows, (count + 1) * sizeof(*rows));
			if (!grown) abort();
			rows = grown;
			if (*cursor)
			{
				if (!cjk_wrap_next(&cursor, TINY_FONT, 300, rows[count], sizeof(rows[count]), &highlight)) abort();
			}
			else rows[count][0] = '\0';
			++count;
		} while (*cursor);
	}
	SDL_Surface *background = render_create_target(320, 200, render_target(VGAScreen).scale);
	render_copy_all(background, VGAScreen);
	const size_t page_rows = warningRed ? 17 : 12;
	for (size_t page = 0; page < count && !ESCPressed; page += page_rows)
	{
		if (page) render_copy_all(VGAScreen, background);
		int y = warningRed ? 10 : 55;
		for (size_t i = page; i < count && i < page + page_rows && !ESCPressed; ++i, y += 10)
			cjk_out_char_glow(10, y, rows[i]);
		textGlowFont = TINY_FONT;
		tempW = 184;
		bool animated = frameCountMax != 0;
		temp = animated ? 1 : 0;
		if (animated) frameCountMax = 6;
		cjk_out_char_glow(JE_fontCenter(miscText[4], TINY_FONT), 184, miscText[4]);
		do
		{
			if (levelWarningDisplay) JE_updateWarning(VGAScreen);
			setDelay(1);
			NETWORK_KEEP_ALIVE();
			wait_delay();
		} while (!(JE_anyButton() || (!frameCountMax && animated) || ESCPressed));
	}
	SDL_DestroySurface(background);
	free(rows);
	levelWarningDisplay = false;
}
