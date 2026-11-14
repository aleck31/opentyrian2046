#ifndef CJK_FONT_H
#define CJK_FONT_H

#include "font.h"

// A face's glyph for a non-ASCII code point from story-font.bin (OTYRFNT2), loaded on first use.
bool cjk_glyph(FontFace face, uint32_t codepoint, Glyph *out);
void cjk_font_shutdown(void);

#endif
