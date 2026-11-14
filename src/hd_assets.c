#include "hd_assets.h"

#include "digest.h"
#include "hd_integrity.h"
#include "file.h"
#include "pack.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool hd_art_enabled = true;
const char *hd_overlay_dir;
struct HDBank {
	Uint8 *data, *rejected_records;
	size_t size;
	Uint32 count;
	bool source_matches;
	unsigned int applied, rejected;
	char name[256];
};

enum { HD_HEADER_SIZE = 56, HD_ENTRY_SIZE = 32, HD_CONTENT_OVERRIDE = 1 };

static Uint16 u16(const Uint8 *p)
{
	return p[0] | (Uint16)p[1] << 8;
}

static Uint32 u32(const Uint8 *p)
{
	return p[0] | (Uint32)p[1] << 8 | (Uint32)p[2] << 16 | (Uint32)p[3] << 24;
}

// A NULL directory means the pack's raw entry.
static bool source_digest(const char *dir, const char *name, Uint8 result[32])
{
	if (!dir)
		return pack_sha256(name, result);
	FILE *file = dir_fopen(dir, name, "rb");
	if (!file)
		return false;
	Digest digest;
	digest_init(&digest, 256);
	Uint8 buffer[8192];
	size_t n;
	while ((n = fread(buffer, 1, sizeof(buffer), file)))
		digest_update(&digest, buffer, n);
	bool ok = !ferror(file);
	fclose(file);
	digest_final(&digest, result);
	return ok;
}

static HDBank *read_bank(FILE *file, const Uint8 source[32], unsigned int kind, const char *directory, const char *name, const char **reason)
{
	if (fseek(file, 0, SEEK_END))
		return NULL;
	long length = ftell(file);
	if (length < 56 || length > 64 * 1024 * 1024 || fseek(file, 0, SEEK_SET))
		return NULL;
	HDBank *bank = calloc(1, sizeof(*bank));
	if (!bank)
		return NULL;
	bank->size = length;
	bank->data = malloc(bank->size);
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
	bank->source_matches = memcmp(header + 16, source, 32) == 0;
	if (memcmp(header, "THD2", 4) || u16(header + 4) != 2 || u16(header + 6) != 2 ||
	    u32(header + 8) != kind ||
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
	if (cursor != bank->size)
		goto invalid;
	bank->rejected_records = calloc(bank->count, 1);
	if (bank->count && !bank->rejected_records)
		goto invalid;
	return bank;
invalid:
	free(bank->data);
	free(bank->rejected_records);
	free(bank);
	return NULL;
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

HDBank *hd_bank_open(const char *source_dir, const char *name, unsigned int kind)
{
	char companion[256], subdir[1024];
	const char *directory = source_dir ? source_dir : data_dir();
	if (snprintf(companion, sizeof(companion), "%s.hd2", name) >= (int)sizeof(companion) ||
	    snprintf(subdir, sizeof(subdir), "%s/hd", directory) >= (int)sizeof(subdir))
		return NULL;
	const char *directories[] = { hd_overlay_dir, subdir, directory };
	Uint8 source[32];
	bool hashed = false;
	for (unsigned int i = 0; i < COUNTOF(directories); ++i)
	{
		if (!directories[i] || !*directories[i])
			continue;
		FILE *file = dir_fopen(directories[i], companion, "rb");
		if (!file)
			continue;
		if (!hashed)
		{
			if (!source_digest(source_dir, name, source))
			{
				fclose(file);
				return NULL;
			}
			hashed = true;
		}
		const char *reason = "invalid file";
		HDBank *bank = read_bank(file, source, kind, directories[i], companion, &reason);
		fclose(file);
		if (bank)
		{
			snprintf(bank->name, sizeof(bank->name), "%s", companion);
			SDL_Log("HD companion %s: %u records", companion, bank->count);
			return bank;
		}
		SDL_Log("HD companion %s: %s, using fallback", companion, reason);
	}
	return NULL;
}

bool hd_bank_apply(HDBank *bank, unsigned int block, unsigned int slot, RenderImage *image)
{
	if (!bank || !image->pixels)
		return false;
	Uint32 key = (Uint32)block << 16 | slot, low = 0, high = bank->count;
	while (low < high)
	{
		Uint32 mid = low + (high - low) / 2;
		const Uint8 *entry = bank->data + HD_HEADER_SIZE + HD_ENTRY_SIZE * mid;
		Uint32 id = (Uint32)u16(entry) << 16 | u16(entry + 2);
		if (id < key)
			low = mid + 1;
		else
			high = mid;
	}
	if (low == bank->count)
		return false;
	const Uint8 *entry = bank->data + HD_HEADER_SIZE + HD_ENTRY_SIZE * low;
	if (u16(entry) != block || u16(entry + 2) != slot)
		return false;
	const bool override = u32(entry + 28) & HD_CONTENT_OVERRIDE;
	const char *reason = "source identity";
	if (!override && !bank->source_matches)
		goto invalid;
	reason = "dimensions";
	if (u16(entry + 4) != image->width / 2 || u16(entry + 6) != image->height / 2 ||
	    u16(entry + 8) != image->width || u16(entry + 10) != image->height)
		goto invalid;
	size_t count = (size_t)image->width * image->height;
	const Uint8 *indices = bank->data + u32(entry + 12), *coverage = bank->data + u32(entry + 20);
	for (size_t i = 0; i < count; ++i)
	{
		reason = "coverage";
		if ((coverage[i] != 0 && coverage[i] != 255) ||
		    (!override && coverage[i] && !image->coverage[i]))
			goto invalid;
	}
	image->content_override = override;
	bool same_mask = true;
	for (size_t i = 0; i < count && same_mask; ++i)
		same_mask = coverage[i] == (image->coverage[i] ? 255 : 0);
	if (!memcmp(indices, image->pixels, count) && same_mask)
	{
		++bank->applied;
		return true;
	}
	// Planes are immutable while queued draws reference them.
	reason = "planes referenced by queued draws";
	if (render_image_shared(image))
		goto invalid;
	Uint8 *pixels = malloc(2 * count);
	reason = "allocation";
	if (!pixels)
		goto invalid;
	memcpy(pixels, indices, count); memcpy(pixels + count, coverage, count);
	free(image->hd_pixels);
	image->hd_pixels = pixels; image->hd_coverage = pixels + count;
	++bank->applied;
	return true;
invalid:
	if (!bank->rejected_records[low])
	{
		bank->rejected_records[low] = 1;
		++bank->rejected;
		SDL_Log("HD record %s %u:%u rejected: %s", bank->name, block, slot, reason);
	}
	return false;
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
	const char *reason = "invalid file";
	HDBank *bank = read_bank(file, identity, 8, directory, name, &reason);
	fclose(file);
	if (!bank)
		goto invalid;
	reason = "manifest identity";
	if (!bank->source_matches)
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
		const int width = u16(entry + 4), height = u16(entry + 6);
		const size_t n = (size_t)4 * width * height;
		// Logical nearest planes are placeholders; the content override planes are authoritative at both art settings.
		Uint8 *logical = calloc(2, (size_t)width * height);
		if (!logical) abort();
		render_image_init(&images[i], width, height, logical, logical + (size_t)width * height);
		free(logical);
		Uint8 *planes = malloc(2 * n);
		if (!planes) abort();
		memcpy(planes, bank->data + u32(entry + 12), n);
		memcpy(planes + n, bank->data + u32(entry + 20), n);
		images[i].hd_pixels = planes;
		images[i].hd_coverage = planes + n;
		images[i].content_override = true;
	}
	SDL_Log("HD UI art %s: %u pieces", name, count);
	free(bank->data);
	free(bank->rejected_records);
	free(bank);
	return true;
invalid:
	SDL_Log("HD UI art %s rejected: %s", name, reason);
	if (bank)
	{
		free(bank->data);
		free(bank->rejected_records);
		free(bank);
	}
	return false;
}

void hd_bank_close(HDBank *bank)
{
	if (!bank)
		return;
	SDL_Log("HD bank: %u applied, %u rejected records", bank->applied, bank->rejected);
	free(bank->data);
	free(bank->rejected_records);
	free(bank);
}
