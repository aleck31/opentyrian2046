#include "cjk_layout.h"
#include "font.h"
#include "i18n.h"

#include <string.h>

static bool in_set(uint32_t cp, const char *text)
{
	uint32_t candidate;
	while (i18n_utf8_next(&text, &candidate)) if (cp == candidate) return true;
	return false;
}

bool cjk_wrap_next(const char **cursor, FontFace face, int width, char *row, size_t size, bool *highlight)
{
	const char *start = *cursor, *p = start, *ends[1024];
	uint32_t codepoints[1024], cp;
	size_t count = 0;
	int used = 0;
	while (*p && count < 1024)
	{
		const char *next = p;
		if (!i18n_utf8_next(&next, &cp)) return false;
		Glyph glyph;
		const int advance = font_glyph(face, cp, &glyph) ? glyph.advance : 0;
		if (used + advance > width) break;
		used += advance;
		codepoints[count] = cp;
		ends[count++] = next;
		p = next;
	}
	if (!count) return false;
	if (*p)
	{
		for (;;)
		{
			const char *next = count ? ends[count - 1] : start;
			uint32_t following = 0;
			i18n_utf8_next(&next, &following);
			size_t last = count;
			while (last && codepoints[last - 1] == '~') --last;
			if (!last) return false;
			bool closing = in_set(following, "。，、！？：；）】》」』〕］｝〉,.!?;:)]}");
			bool opening = in_set(codepoints[last - 1], "（【《「『〔［｛〈([{");
			if (!closing && !opening) break;
			count = last - 1;
			if (!count) return false;
		}
		p = ends[count - 1];
	}
	bool next_highlight = *highlight;
	for (size_t i = 0; i < count; ++i) if (codepoints[i] == '~') next_highlight = !next_highlight;
	size_t bytes = (size_t)(p - start), prefix = *highlight ? 1 : 0, suffix = next_highlight ? 1 : 0;
	if (bytes + prefix + suffix + 1 > size) return false;
	if (prefix) row[0] = '~';
	memcpy(row + prefix, start, bytes);
	if (suffix) row[prefix + bytes] = '~';
	row[prefix + bytes + suffix] = '\0';
	*highlight = next_highlight;
	*cursor = p;
	return true;
}
