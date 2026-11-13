#ifndef CJK_LAYOUT_H
#define CJK_LAYOUT_H

#include <stdbool.h>
#include <stddef.h>

// Advances at Unicode boundaries; `highlight` carries ~ formatting across rows.
bool cjk_wrap_next(const char **cursor, unsigned font, int width, char *row, size_t size, bool *highlight);
void cjk_story_display(void);
void cjk_out_char_glow(int x, int y, const char *text);

#endif
