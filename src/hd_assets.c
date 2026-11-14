#include "hd_assets.h"

#include "hd_integrity.h"
#include "file.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *hd_overlay_dir;

enum { HD_HEADER_SIZE = 56, HD_ENTRY_SIZE = 32, HD_CONTENT_OVERRIDE = 1, HD_KIND_UI = 8 };

typedef struct
{
	Uint8 *data;
	size_t size;
	Uint32 count;
} UiBank;

static Uint16 u16(const Uint8 *p)
{
	return p[0] | (Uint16)p[1] << 8;
}

static Uint32 u32(const Uint8 *p)
{
	return p[0] | (Uint32)p[1] << 8 | (Uint32)p[2] << 16 | (Uint32)p[3] << 24;
}

// A complete THD2 v2 kind-8 file, its integrity index entry and layout checked; NULL with a reason otherwise.
static bool read_bank(FILE *file, const char *directory, const char *name, UiBank *bank, const char **reason)
{
	*reason = "invalid file";
	if (fseek(file, 0, SEEK_END))
		return false;
	long length = ftell(file);
	if (length < HD_HEADER_SIZE || length > 64 * 1024 * 1024 || fseek(file, 0, SEEK_SET))
		return false;
	*bank = (UiBank){ malloc(length), length, 0 };
	if (!bank->data || fread(bank->data, 1, bank->size, file) != bank->size)
		goto invalid;
	const char *failure = hd_integrity_check(directory, name, bank->data, bank->size);
	if (failure)
	{
		*reason = failure;
		goto invalid;
	}
	const Uint8 *header = bank->data;
	bank->count = u32(header + 12);
	if (memcmp(header, "THD2", 4) || u16(header + 4) != 2 || u16(header + 6) != 2 || u32(header + 8) != HD_KIND_UI ||
	    bank->count > (bank->size - HD_HEADER_SIZE) / HD_ENTRY_SIZE || u32(header + 48) != HD_HEADER_SIZE ||
	    u32(header + 52) != HD_HEADER_SIZE + HD_ENTRY_SIZE * bank->count)
		goto invalid;
	size_t cursor = HD_HEADER_SIZE + HD_ENTRY_SIZE * bank->count;
	Uint32 previous = 0;
	for (Uint32 i = 0; i < bank->count; ++i)
	{
		const Uint8 *entry = bank->data + HD_HEADER_SIZE + HD_ENTRY_SIZE * i;
		Uint32 id = (Uint32)u16(entry) << 16 | u16(entry + 2);
		size_t pixels = (size_t)u16(entry + 8) * u16(entry + 10);
		if ((i && id <= previous) || !pixels || (u32(entry + 28) & ~HD_CONTENT_OVERRIDE) ||
		    u16(entry + 8) != 2u * u16(entry + 4) || u16(entry + 10) != 2u * u16(entry + 6) ||
		    u32(entry + 12) != cursor || u32(entry + 16) != pixels ||
		    pixels > (bank->size - cursor) / 2 ||
		    u32(entry + 20) != cursor + pixels || u32(entry + 24) != pixels)
			goto invalid;
		cursor += 2 * pixels;
		previous = id;
	}
	if (cursor == bank->size)
		return true;
invalid:
	free(bank->data);
	bank->data = NULL;
	return false;
}

static FILE *companion_open(const char *name, char *directory)
{
	char subdir[1024];
	if (snprintf(subdir, sizeof(subdir), "%s/hd", data_dir()) >= (int)sizeof(subdir))
		return NULL;
	const char *directories[] = { hd_overlay_dir, subdir, data_dir() };
	for (unsigned int i = 0; i < COUNTOF(directories); ++i)
		if (directories[i] && *directories[i])
		{
			FILE *file = dir_fopen(directories[i], name, "rb");
			if (file)
			{
				if (directory) snprintf(directory, 1024, "%s", directories[i]);
				return file;
			}
		}
	return NULL;
}

FILE *hd_companion_open(const char *name)
{
	return companion_open(name, NULL);
}

bool hd_ui_load(const char *name, const Uint8 identity[32], const HDUiPiece *pieces, unsigned int count, RenderImage *images)
{
	char directory[1024];
	FILE *file = companion_open(name, directory);
	if (!file)
	{
		SDL_Log("HD UI art %s not found", name);
		return false;
	}
	const char *reason;
	UiBank storage, *bank = NULL;
	const bool read = read_bank(file, directory, name, &storage, &reason);
	fclose(file);
	if (!read)
		goto invalid;
	bank = &storage;
	reason = "manifest identity";
	if (memcmp(bank->data + 16, identity, 32))
		goto invalid;
	reason = "piece set";
	if (bank->count != count)
		goto invalid;
	for (unsigned int i = 0; i < count; ++i)
	{
		const Uint8 *entry = NULL;
		for (Uint32 j = 0; j < bank->count && !entry; ++j)
		{
			const Uint8 *candidate = bank->data + HD_HEADER_SIZE + HD_ENTRY_SIZE * j;
			if (u16(candidate) == pieces[i].block && u16(candidate + 2) == pieces[i].slot)
				entry = candidate;
		}
		reason = "piece set";
		if (!entry || u16(entry + 4) != pieces[i].width || u16(entry + 6) != pieces[i].height)
			goto invalid;
		reason = "flags";
		if (u32(entry + 28) != HD_CONTENT_OVERRIDE)
			goto invalid;
		const size_t n = (size_t)u16(entry + 8) * u16(entry + 10);
		const Uint8 *coverage = bank->data + u32(entry + 20);
		reason = "coverage";
		for (size_t k = 0; k < n; ++k)
			if (coverage[k] != 0 && coverage[k] != 255)
				goto invalid;
	}
	for (unsigned int i = 0; i < count; ++i)
	{
		const Uint8 *entry = NULL;
		for (Uint32 j = 0; j < bank->count && !entry; ++j)
		{
			const Uint8 *candidate = bank->data + HD_HEADER_SIZE + HD_ENTRY_SIZE * j;
			if (u16(candidate) == pieces[i].block && u16(candidate + 2) == pieces[i].slot)
				entry = candidate;
		}
		const int width = u16(entry + 8), height = u16(entry + 10);
		const size_t n = (size_t)width * height;
		// Authored UI art has no original pixels: its HD planes serve every target.
		Uint8 *planes = malloc(2 * n);
		if (!planes) abort();
		memcpy(planes, bank->data + u32(entry + 12), n);
		memcpy(planes + n, bank->data + u32(entry + 20), n);
		render_image_wrap(&images[i], width, height, planes);
		images[i].hd_pixels = images[i].pixels;
		images[i].hd_coverage = images[i].coverage;
		images[i].authored = true;
	}
	SDL_Log("HD UI art %s: %u pieces", name, count);
	free(bank->data);
	return true;
invalid:
	SDL_Log("HD UI art %s rejected: %s", name, reason);
	if (bank)
		free(bank->data);
	return false;
}
