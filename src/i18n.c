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

static struct {
	unsigned episode, record;
	bool hint;
	char *text;
} *strings;
static size_t strings_count;
static bool catalog_loaded, episode_valid[6];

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

static bool source_matches(unsigned episode, const char *expected)
{
	char filename[32], actual[65];
	snprintf(filename, sizeof(filename), "levels%u.dat", episode);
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

void i18n_shutdown(void)
{
	for (size_t i = 0; i < strings_count; ++i) free(strings[i].text);
	free(strings);
	strings = NULL;
	strings_count = 0;
	catalog_loaded = false;
	memset(episode_valid, 0, sizeof(episode_valid));
}

static void load_catalog(void)
{
	catalog_loaded = true;
	FILE *file = i18n_open_asset("story.zh.tsv");
	if (!file) return;
	char line[4224];
	bool ok = fgets(line, sizeof(line), file) && !strcmp(line, "OTYRSTORY1\tzh\n");
	bool source_seen[6] = {false};
	while (ok && fgets(line, sizeof(line), file))
	{
		size_t length = strlen(line);
		if (!length || line[length - 1] != '\n') { ok = false; break; }
		line[length - 1] = '\0';
		unsigned ep, record;
		char digest[65], extra;
		if (!strncmp(line, "source\t", 7))
		{
			if (sscanf(line, "source\t%u\t%64[0123456789abcdef]%c", &ep, digest, &extra) != 2 ||
			    ep < 1 || ep > 5 || strlen(digest) != 64 || source_seen[ep]) { ok = false; break; }
			source_seen[ep] = true;
			episode_valid[ep] = source_matches(ep, digest);
			continue;
		}
		char *text = strchr(line, '\t');
		if (!text) { ok = false; break; }
		*text++ = '\0';
		char context[16], canonical[64];
		if (sscanf(line, "ep%u.r%u.%15s", &ep, &record, context) != 3 || ep < 1 || ep > 5 ||
		    !record || record > 1024 || (strcmp(context, "briefing") && strcmp(context, "hint"))) { ok = false; break; }
		snprintf(canonical, sizeof(canonical), "ep%u.r%04u.%s", ep, record, context);
		if (strcmp(line, canonical) || !valid_text(text) || strlen(text) > 1024 ||
		    strchr("]*#", text[0]) || strings_count >= 4096) { ok = false; break; }
		for (size_t i = 0; i < strings_count; ++i)
			if (strings[i].episode == ep && strings[i].record == record) ok = false;
		if (!ok) break;
		void *grown = realloc(strings, (strings_count + 1) * sizeof(*strings));
		if (!grown) { ok = false; break; }
		strings = grown;
		char *copy = strdup(text);
		if (!copy) { ok = false; break; }
		strings[strings_count].episode = ep;
		strings[strings_count].record = record;
		strings[strings_count].hint = !strcmp(context, "hint");
		strings[strings_count++].text = copy;
	}
	for (unsigned ep = 1; ep <= 5; ++ep) ok &= source_seen[ep];
	ok &= !ferror(file);
	fclose(file);
	if (!ok)
	{
		fprintf(stderr, "i18n: invalid story.zh.tsv; using English\n");
		i18n_shutdown();
		catalog_loaded = true;
	}
}

void i18n_read_story(char *text, size_t size, FILE *file, unsigned *record)
{
	read_encrypted_pascal_string(text, size, file);
	++*record;
}

const char *i18n_story(unsigned episode, unsigned record, const char *context, const char *english)
{
	if (!i18n_chinese || episode < 1 || episode > 5) return english;
	if (!catalog_loaded) load_catalog();
	if (!episode_valid[episode]) return english;
	for (size_t i = 0; i < strings_count; ++i)
		if (strings[i].episode == episode && strings[i].record == record &&
		    strings[i].hint == !strcmp(context, "hint"))
		{
			if (!cjk_font_supports(strings[i].text)) return english;
			i18n_story_screen = true;
			return strings[i].text;
		}
	return english;
}
