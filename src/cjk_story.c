#include "cjk_layout.h"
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

void cjk_story_display(void)
{
	// Chinese lines take the story face; untranslated English lines keep the tiny font.
	struct { char text[1030]; bool chinese; } *rows = NULL;
	size_t count = 0;
	for (unsigned i = 0; i < levelWarningLines && i < COUNTOF(levelWarningText); ++i)
	{
		const char *cursor = levelWarningText[i];
		const bool chinese = text_cursor(cursor).utf8;
		bool highlight = false;
		do
		{
			void *grown = realloc(rows, (count + 1) * sizeof(*rows));
			if (!grown) abort();
			rows = grown;
			rows[count].chinese = chinese;
			if (*cursor)
			{
				if (!cjk_wrap_next(&cursor, chinese ? FACE_STORY : FACE_TINY, 300, rows[count].text, sizeof(rows[count].text), &highlight)) abort();
			}
			else rows[count].text[0] = '\0';
			++count;
		} while (*cursor);
	}
	SDL_Surface *background = render_create_target(320, 200, render_target(VGAScreen).scale);
	render_copy_all(background, VGAScreen);
	// Rows 11 apart fit the story face's 9-row glyphs; the warning colour and the @ bank stay, other Chinese text is beige.
	const size_t page_rows = warningRed ? 15 : 11;
	const Uint8 bank = warningRed ? 7 : useLastBank ? 15 : 11;
	for (size_t page = 0; page < count && !ESCPressed; page += page_rows)
	{
		if (page) render_copy_all(VGAScreen, background);
		int y = warningRed ? 10 : 55;
		for (size_t i = page; i < count && i < page + page_rows && !ESCPressed; ++i, y += 11)
		{
			if (rows[i].chinese)
				text_glow(10, y, rows[i].text, FACE_STORY, bank);
			else
				JE_outCharGlow(10, y, rows[i].text);
		}
		textGlowFont = TINY_FONT;
		tempW = 184;
		bool animated = frameCountMax != 0;
		temp = animated ? 1 : 0;
		if (animated) frameCountMax = 6;
		JE_outCharGlow(JE_fontCenter(miscText[4], TINY_FONT), 184, miscText[4]);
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
