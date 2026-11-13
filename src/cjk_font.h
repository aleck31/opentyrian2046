#ifndef CJK_FONT_H
#define CJK_FONT_H

#include "render.h"

bool cjk_font_handles(const char *text);
bool cjk_font_supports(const char *text);
int cjk_font_width(const char *text, unsigned font);
int cjk_font_advance(uint32_t codepoint, unsigned font);
void cjk_font_draw(SDL_Surface *surface, int x, int y, const char *text, unsigned font, RenderEffect effect, Uint8 hue, int value);
void cjk_font_shutdown(void);

#endif
