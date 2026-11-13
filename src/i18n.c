#include "i18n.h"
#include "digest.h"
#include "cjk_font.h"
#include "file.h"
#include "helptext.h"

#include <stdlib.h>
#include <string.h>

bool i18n_chinese;
bool i18n_story_screen;
const char *i18n_directory;

typedef enum { STORY_BRIEFING, STORY_HINT, CUBE_TITLE, CUBE_HEADER, CUBE_LINE } TextField;
typedef struct {
	unsigned episode, record, cube;
	TextField field;
	char *text;
} Translation;
typedef struct {
	Translation *strings;
	size_t count;
	bool loaded, valid[6];
} Catalog;
static Catalog stories, datacubes;

FILE *i18n_open_asset(const char *name)
{
	if (i18n_directory)
		return dir_fopen(i18n_directory, name, "rb");
	char path[1024];
	if (snprintf(path, sizeof(path), "%s/i18n", data_dir()) >= sizeof(path))
		return NULL;
	FILE *file = dir_fopen(path, name, "rb");
	return file ? file : dir_fopen("assets/i18n", name, "rb");
}

bool i18n_utf8_next(const char **text, uint32_t *codepoint)
{
	const unsigned char *p = (const unsigned char *)*text;
	if (!*p) return false;
	uint32_t c = *p++;
	unsigned continuation = 0;
	uint32_t minimum = 0;
	if (c >= 0xc2 && c <= 0xdf) { c &= 0x1f; continuation = 1; minimum = 0x80; }
	else if (c >= 0xe0 && c <= 0xef) { c &= 0x0f; continuation = 2; minimum = 0x800; }
	else if (c >= 0xf0 && c <= 0xf4) { c &= 7; continuation = 3; minimum = 0x10000; }
	else if (c >= 0x80) return false;
	for (unsigned i = 0; i < continuation; ++i)
	{
		if (*p < 0x80 || *p > 0xbf) return false;
		c = (c << 6) | (*p++ & 0x3f);
	}
	if (c < minimum || c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff)) return false;
	*text = (const char *)p;
	*codepoint = c;
	return true;
}

static bool valid_text(const char *text)
{
	const char *p = text;
	uint32_t c;
	while (*p)
		if (!i18n_utf8_next(&p, &c) || c < 32 || c == 127) return false;
	return true;
}

static bool source_matches(unsigned episode, const char *expected, bool cubes)
{
	char filename[32], actual[65];
	snprintf(filename, sizeof(filename), cubes ? "cubetxt%u.dat" : "levels%u.dat", episode);
	FILE *file = dir_fopen(data_dir(), filename, "rb");
	if (!file) return false;
	Digest digest;
	unsigned char buffer[4096], result[32];
	digest_init(&digest, 256);
	size_t count;
	while ((count = fread(buffer, 1, sizeof(buffer), file))) digest_update(&digest, buffer, count);
	bool ok = !ferror(file);
	fclose(file);
	digest_final(&digest, result);
	digest_hex(result, sizeof(result), actual);
	return ok && !strcmp(expected, actual);
}

static void free_catalog(Catalog *catalog)
{
	for (size_t i = 0; i < catalog->count; ++i) free(catalog->strings[i].text);
	free(catalog->strings);
	*catalog = (Catalog){0};
}

void i18n_shutdown(void)
{
	free_catalog(&stories);
	free_catalog(&datacubes);
}

static bool parse_id(const char *id, bool cubes, Translation *row)
{
	char context[16], canonical[64], extra;
	unsigned ep, record = 0, cube = 0;
	TextField field;
	if (cubes)
	{
		if (sscanf(id, "ep%u.cube%u.%15s", &ep, &cube, context) != 3 || cube < 1 || cube > 255) return false;
		if (!strcmp(context, "title")) field = CUBE_TITLE;
		else if (!strcmp(context, "header")) field = CUBE_HEADER;
		else if (sscanf(context, "line%u%c", &record, &extra) == 1 && record && record <= 4096) field = CUBE_LINE;
		else return false;
		if (field == CUBE_LINE) snprintf(context, sizeof(context), "line%04u", record);
		snprintf(canonical, sizeof(canonical), "ep%u.cube%03u.%s", ep, cube, context);
	}
	else
	{
		if (sscanf(id, "ep%u.r%u.%15s", &ep, &record, context) != 3 || !record || record > 1024) return false;
		if (!strcmp(context, "briefing")) field = STORY_BRIEFING;
		else if (!strcmp(context, "hint")) field = STORY_HINT;
		else return false;
		snprintf(canonical, sizeof(canonical), "ep%u.r%04u.%s", ep, record, context);
	}
	if (ep < 1 || ep > 5 || strcmp(id, canonical)) return false;
	*row = (Translation){.episode = ep, .record = record, .cube = cube, .field = field};
	return true;
}

static void load_catalog(Catalog *catalog, bool cubes)
{
	catalog->loaded = true;
	const char *name = cubes ? "datacubes.zh.tsv" : "story.zh.tsv";
	FILE *file = i18n_open_asset(name);
	if (!file) return;
	char line[4224];
	bool ok = fgets(line, sizeof(line), file) && !strcmp(line, cubes ? "OTYRCUBES1\tzh\n" : "OTYRSTORY1\tzh\n");
	bool source_seen[6] = {false};
	while (ok && fgets(line, sizeof(line), file))
	{
		size_t length = strlen(line);
		if (!length || line[length - 1] != '\n') { ok = false; break; }
		line[length - 1] = '\0';
		unsigned ep;
		char digest[65], extra;
		if (!strncmp(line, "source\t", 7))
		{
			if (sscanf(line, "source\t%u\t%64[0123456789abcdef]%c", &ep, digest, &extra) != 2 ||
			    ep < 1 || ep > 5 || strlen(digest) != 64 || source_seen[ep]) { ok = false; break; }
			source_seen[ep] = true;
			catalog->valid[ep] = source_matches(ep, digest, cubes);
			continue;
		}
		char *text = strchr(line, '\t');
		if (!text) { ok = false; break; }
		*text++ = '\0';
		Translation row;
		if (!parse_id(line, cubes, &row) || !valid_text(text) || strlen(text) > 1024 ||
		    strchr("]*#", text[0]) || catalog->count >= 8192) { ok = false; break; }
		for (size_t i = 0; i < catalog->count; ++i)
		{
			const Translation *old = &catalog->strings[i];
			if (old->episode == row.episode && old->record == row.record && old->cube == row.cube && old->field == row.field) ok = false;
		}
		if (!ok) break;
		void *grown = realloc(catalog->strings, (catalog->count + 1) * sizeof(*catalog->strings));
		if (!grown) { ok = false; break; }
		catalog->strings = grown;
		row.text = strdup(text);
		if (!row.text) { ok = false; break; }
		catalog->strings[catalog->count++] = row;
	}
	for (unsigned ep = 1; ep <= 5; ++ep) ok &= source_seen[ep];
	ok &= !ferror(file);
	fclose(file);
	if (!ok)
	{
		fprintf(stderr, "i18n: invalid %s; using English\n", name);
		free_catalog(catalog);
		catalog->loaded = true;
	}
}

static const char *lookup(Catalog *catalog, bool cubes, unsigned episode, unsigned cube, unsigned record, TextField field, const char *english)
{
	if (!i18n_chinese || episode < 1 || episode > 5) return english;
	if (!catalog->loaded) load_catalog(catalog, cubes);
	if (!catalog->valid[episode]) return english;
	for (size_t i = 0; i < catalog->count; ++i)
	{
		const Translation *row = &catalog->strings[i];
		if (row->episode == episode && row->cube == cube && row->record == record && row->field == field)
			return cjk_font_supports(row->text) ? row->text : english;
	}
	return english;
}

void i18n_read_story(char *text, size_t size, FILE *file, unsigned *record)
{
	read_encrypted_pascal_string(text, size, file);
	++*record;
}

const char *i18n_story(unsigned episode, unsigned record, const char *context, const char *english)
{
	const char *text = lookup(&stories, false, episode, 0, record, !strcmp(context, "hint") ? STORY_HINT : STORY_BRIEFING, english);
	if (text != english) i18n_story_screen = true;
	return text;
}

const char *i18n_cube(unsigned episode, unsigned cube, const char *field, unsigned line, const char *english)
{
	TextField kind;
	if (!strcmp(field, "title")) kind = CUBE_TITLE;
	else if (!strcmp(field, "header")) kind = CUBE_HEADER;
	else if (!strcmp(field, "line")) kind = CUBE_LINE;
	else return english;
	return lookup(&datacubes, true, episode, cube, kind == CUBE_LINE ? line : 0, kind, english);
}
