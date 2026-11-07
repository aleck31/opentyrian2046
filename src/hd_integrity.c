#include "hd_integrity.h"

#include "diagnostics.h"
#include "file.h"

#include <stdio.h>
#include <string.h>

#define INDEX_HEADER "THD2INDEX 2 CRC32\n"
enum { INDEX_MAX_FILES = 1024, INDEX_MAX_BYTES = 384 * INDEX_MAX_FILES, COMPANION_MAX_BYTES = 64 * 1024 * 1024 };

#include "hd_crc32_table.inc"

static Uint32 crc32(const void *data, size_t size)
{
	const Uint8 *bytes = data;
	Uint32 crc = 0xffffffffu;
	while (size >= 8)
	{
		Uint32 first, second;
		memcpy(&first, bytes, 4);
		memcpy(&second, bytes + 4, 4);
		first = SDL_Swap32LE(first) ^ crc;
		second = SDL_Swap32LE(second);
		crc = crc32_table[7][first & 255] ^ crc32_table[6][(first >> 8) & 255] ^
		      crc32_table[5][(first >> 16) & 255] ^ crc32_table[4][first >> 24] ^
		      crc32_table[3][second & 255] ^ crc32_table[2][(second >> 8) & 255] ^
		      crc32_table[1][(second >> 16) & 255] ^ crc32_table[0][second >> 24];
		bytes += 8;
		size -= 8;
	}
	while (size--)
		crc = (crc >> 8) ^ crc32_table[0][(crc ^ *bytes++) & 255];
	return crc ^ 0xffffffffu;
}

static int hex_digit(char c)
{
	return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

static bool entry(char *line, Uint32 *checksum, size_t *size, char **name)
{
	size_t length = strlen(line);
	if (!length || line[length - 1] != '\n')
		return false;
	line[length - 1] = 0;
	char *bytes = strchr(line, '\t');
	if (!bytes || bytes - line != 8)
		return false;
	*bytes++ = 0;
	*checksum = 0;
	for (unsigned int i = 0; i < 8; ++i)
	{
		int digit = hex_digit(line[i]);
		if (digit < 0)
			return false;
		*checksum = (*checksum << 4) | digit;
	}
	char *separator = strchr(bytes, '\t');
	if (!separator)
		return false;
	*separator = 0;
	*name = separator + 1;
	size_t digits = strlen(bytes);
	if (!digits || digits > 8 || (digits > 1 && bytes[0] == '0'))
		return false;
	*size = 0;
	for (size_t i = 0; i < digits; ++i)
	{
		if (bytes[i] < '0' || bytes[i] > '9')
			return false;
		*size = 10 * *size + bytes[i] - '0';
	}
	if (*size > COMPANION_MAX_BYTES)
		return false;
	length = strlen(*name);
	if (length <= 4 || length > 255 || strcmp(*name + length - 4, ".hd2"))
		return false;
	for (size_t i = 0; i < length; ++i)
		if ((unsigned char)(*name)[i] < 33 || (unsigned char)(*name)[i] > 126 || (*name)[i] == '/' || (*name)[i] == '\\')
			return false;
	return true;
}

const char *hd_integrity_check(const char *directory, const char *name, const void *data, size_t size)
{
	Uint64 start = diagnostics_enabled ? SDL_GetTicksNS() : 0;
	FILE *file = dir_fopen(directory, "thd2.index", "rb");
	if (!file)
		return "integrity index missing";
	char line[384], previous[256] = "";
	Uint32 expected = 0;
	size_t expected_size = 0, total = 0;
	unsigned int count = 0;
	bool found = false, valid = fgets(line, sizeof(line), file) && strcmp(line, INDEX_HEADER) == 0;
	total = valid ? strlen(line) : 0;
	while (valid && fgets(line, sizeof(line), file))
	{
		Uint32 checksum;
		size_t bytes;
		char *filename;
		total += strlen(line);
		if (++count > INDEX_MAX_FILES || total > INDEX_MAX_BYTES || !entry(line, &checksum, &bytes, &filename) || strcmp(filename, previous) <= 0)
		{
			valid = false;
			break;
		}
		snprintf(previous, sizeof(previous), "%s", filename);
		if (strcmp(filename, name) == 0)
		{
			expected = checksum;
			expected_size = bytes;
			found = true;
		}
	}
	valid = valid && !ferror(file);
	fclose(file);
	if (!valid)
		return "integrity index invalid";
	if (!found)
		return "integrity entry missing";
	if (size != expected_size)
		return "integrity size mismatch";
	if (crc32(data, size) != expected)
		return "integrity CRC-32 mismatch";
	if (diagnostics_enabled)
		SDL_Log("HD integrity %s: %zu bytes verified in %.3f ms", name, size, (SDL_GetTicksNS() - start) / 1e6);
	return NULL;
}
