// English cubes retain their original byte-limited buffers and wrapping.
static const int cube_cjk_width = 148; // Reserve two logical pixels for the text shadow.

static void cube_release_translation(struct cube_struct *item)
{
	if (item->localized_text) item->last_line = item->english_last_line;
	free(item->localized_text);
	item->localized_text = NULL;
	item->localized_rows = 0;
	item->localized_title = item->localized_header = NULL;
}

// The large face has no CJK glyphs yet: a header it can't show takes the normal face.
static unsigned cube_header_font(const char *header)
{
	return !text_supported(header, FACE_LARGE) && text_supported(header, FACE_NORMAL) ? SMALL_FONT_SHAPES : FONT_SHAPES;
}

static const char *cube_title(int slot)
{
	return cube[slot].localized_title ? cube[slot].localized_title : cube[slot].title;
}

static const char *cube_header(int slot)
{
	return cube[slot].localized_header ? cube[slot].localized_header : cube[slot].header;
}

static const char *cube_row(int slot, unsigned row)
{
	return cube[slot].localized_text ? cube[slot].localized_text[row] : cube[slot].text[row];
}

static int cube_scroll_end(int slot)
{
	return MAX(cube[slot].last_line - 9, 0) * 12;
}

static bool cube_title_fits(const char *text)
{
	unsigned rows = 0;
	bool highlight = false;
	char row[1030];
	while (*text)
		if (++rows > 3 || !cjk_wrap_next(&text, FACE_TINY, 116, row, sizeof(row), &highlight)) return false;
	return true;
}

static void cube_draw_title(int x, int y, const char *text)
{
	bool highlight = false;
	char row[1030];
	while (*text)
	{
		if (!cjk_wrap_next(&text, FACE_TINY, 116, row, sizeof(row), &highlight)) return;
		JE_textShade(VGAScreen, x, y, row, helpBoxColor, helpBoxBrightness, helpBoxShadeType);
		y += verticalHeight;
	}
	helpBoxColor = 12;
	helpBoxShadeType = FULL_SHADE;
}

static bool cube_append_row(struct cube_struct *item, const char *text)
{
	if (item->localized_rows >= 4096) return false;
	void *grown = realloc(item->localized_text, (item->localized_rows + 1) * sizeof(*item->localized_text));
	if (!grown) return false;
	item->localized_text = grown;
	strlcpy(item->localized_text[item->localized_rows++], text, sizeof(*item->localized_text));
	return true;
}

static bool cube_wrap_paragraph(struct cube_struct *item, const char *text)
{
	bool highlight = false;
	char row[1030];
	while (*text)
		if (!cjk_wrap_next(&text, FACE_TINY, cube_cjk_width, row, sizeof(row), &highlight) || !cube_append_row(item, row)) return false;
	return true;
}

static bool cube_load_translation(int slot, unsigned index)
{
	struct cube_struct *item = &cube[slot];
	FILE *file = pack_fopen(cube_file);
	if (!file) return false;
	char source[256];
	for (unsigned found = 0; found < index;)
	{
		read_encrypted_pascal_string(source, sizeof(source), file);
		found += source[0] == '*';
	}
	read_encrypted_pascal_string(source, sizeof(source), file);
	const char *title = i18n_cube(episodeNum, index, "title", 0, item->title);
	if (title != item->title && cube_title_fits(title)) item->localized_title = title;
	read_encrypted_pascal_string(source, sizeof(source), file);
	const char *header = i18n_cube(episodeNum, index, "header", 0, item->header);
	unsigned header_font = cube_header_font(header);
	if (header != item->header && text_supported(header, header_font) &&
	    JE_textWidth(header, header_font) <= 140 && JE_textWidth(header, TINY_FONT) <= 140)
		item->localized_header = header;
	bool translated = item->localized_title || item->localized_header;
	char *paragraph = NULL;
	size_t paragraph_length = 0;
	bool ok = true;
	for (unsigned line = 1; ok; ++line)
	{
		read_encrypted_pascal_string(source, sizeof(source), file);
		if (source[0] == '*') break;
		const char *text = i18n_cube(episodeNum, index, "line", line, source);
		translated |= text != source;
		if (!*text)
		{
			if (paragraph_length)
			{
				ok = cube_wrap_paragraph(item, paragraph);
				free(paragraph);
				paragraph = NULL;
				paragraph_length = 0;
			}
			else for (unsigned i = 0; ok && i < 4; ++i) ok = cube_append_row(item, "");
			continue;
		}
		char fallback[512];
		if (text == source)
		{
			// The original cube files' only non-ASCII character is CP437's degree sign.
			size_t offset = 0;
			for (const unsigned char *p = (const unsigned char *)source; *p; ++p)
			{
				if (*p == 0xf8) { fallback[offset++] = (char)0xc2; fallback[offset++] = (char)0xb0; }
				else fallback[offset++] = (char)*p;
			}
			fallback[offset] = '\0';
			text = fallback;
		}
		size_t bytes = strlen(text);
		bool space = paragraph_length && (unsigned char)paragraph[paragraph_length - 1] < 128 && (unsigned char)*text < 128 &&
		             paragraph[paragraph_length - 1] != ' ' && *text != ' ';
		char *grown = realloc(paragraph, paragraph_length + space + bytes + 1);
		if (!grown) { ok = false; break; }
		paragraph = grown;
		if (space) paragraph[paragraph_length++] = ' ';
		memcpy(paragraph + paragraph_length, text, bytes + 1);
		paragraph_length += bytes;
	}
	if (ok && paragraph_length) ok = cube_wrap_paragraph(item, paragraph);
	free(paragraph);
	fclose(file);
	if (!ok || !translated)
	{
		cube_release_translation(item);
		return false;
	}
	while (item->localized_rows && !*item->localized_text[item->localized_rows - 1]) --item->localized_rows;
	if (!item->localized_text)
	{
		if (!cube_append_row(item, "")) { cube_release_translation(item); return false; }
		item->localized_rows = 0;
	}
	item->last_line = item->localized_rows;
	return true;
}
