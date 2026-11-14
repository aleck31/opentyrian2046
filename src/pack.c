#include "pack.h"

#include "diagnostics.h"
#include "digest.h"
#include "file.h"
#include "video.h"

#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

enum { HEADER_SIZE = 64, ENTRY_SIZE = 48, NAME_SIZE = 32, MAX_ENTRIES = 1024, ALIGNMENT = 16 };

const char *pack_path;
static const Uint8 *pack_data;
static size_t pack_size;
static unsigned int pack_count;
static bool *pack_verified;

#include "hd_crc32_table.inc"

Uint32 pack_crc32(const void *data, size_t size)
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

static Uint16 u16(const Uint8 *p)
{
	return p[0] | (Uint16)p[1] << 8;
}

static Uint32 u32(const Uint8 *p)
{
	return p[0] | (Uint32)p[1] << 8 | (Uint32)p[2] << 16 | (Uint32)p[3] << 24;
}

static Uint64 u64(const Uint8 *p)
{
	return u32(p) | (Uint64)u32(p + 4) << 32;
}

static const Uint8 *entry_at(const Uint8 *data, unsigned int index)
{
	return data + HEADER_SIZE + (size_t)ENTRY_SIZE * index;
}

// Printable ASCII without spaces, 1-31 bytes, NUL-padded.
static bool name_valid(const Uint8 *name)
{
	unsigned int length = 0;
	while (length < NAME_SIZE && name[length])
		if (name[length] < 33 || name[length++] > 126)
			return false;
	if (length == 0 || length == NAME_SIZE)
		return false;
	while (length < NAME_SIZE)
		if (name[length++])
			return false;
	return true;
}

static bool entry_crc_matches(const Uint8 *data, const Uint8 *entry)
{
	return pack_crc32(data + u32(entry + 36), u32(entry + 40)) == u32(entry + 44);
}

const char *pack_validate(const Uint8 *data, size_t size, bool payloads)
{
	if (size < HEADER_SIZE)
		return "truncated header";
	if (memcmp(data, "OT2046PK", 8))
		return "bad magic";
	if (u16(data + 8) != PACK_FORMAT)
		return "unsupported format version";
	if (u16(data + 10) != ENTRY_SIZE || u32(data + 16) != HEADER_SIZE)
		return "unexpected table layout";
	const Uint32 count = u32(data + 12);
	if (count > MAX_ENTRIES)
		return "too many entries";
	if (u64(data + 24) != size)
		return "file size differs from header";
	const size_t table_end = HEADER_SIZE + (size_t)ENTRY_SIZE * count;
	if (table_end > size)
		return "truncated table";
	if (pack_crc32(data + HEADER_SIZE, table_end - HEADER_SIZE) != u32(data + 20))
		return "table CRC mismatch";
	size_t cursor = table_end;
	for (Uint32 i = 0; i < count; ++i)
	{
		const Uint8 *entry = entry_at(data, i);
		if (!name_valid(entry))
			return "invalid entry name";
		if (i && memcmp(entry_at(data, i - 1), entry, NAME_SIZE) >= 0)
			return "entries not sorted by name";
		const Uint32 kind = u32(entry + 32), offset = u32(entry + 36), length = u32(entry + 40);
		if (kind != PACK_RAW && kind != PACK_IMAGES)
			return "invalid entry kind";
		if (offset % ALIGNMENT || offset < cursor)
			return "misaligned or overlapping entry";
		if (offset > size || length > size - offset)
			return "entry outside the file";
		if (payloads && !entry_crc_matches(data, entry))
			return "entry CRC mismatch";
		cursor = offset + length;
	}
	return NULL;
}

void pack_fail(const char *what)
{
	char message[512];
	snprintf(message, sizeof(message), "The game data (tyrian2046.pak) is missing or damaged: %s. Reinstall OpenTyrian 2046; desktop builds need --pack=FILE.", what);
	fprintf(stderr, "error: %s\n", message);
	SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenTyrian 2046", message, main_window);
	exit(EXIT_FAILURE);
}

const char *pack_locate(void)
{
	static char path[1024];
	if (pack_path)
		return pack_path;
	if (!*data_dir() || snprintf(path, sizeof(path), "%s/tyrian2046.pak", data_dir()) >= (int)sizeof(path))
		return NULL;
	return path;
}

void pack_open(const char *path)
{
	if (!path)
		pack_fail("not found");
	const int fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		pack_fail("cannot open it");
	struct stat status;
	if (fstat(fd, &status) || status.st_size <= 0 || (Uint64)status.st_size > SIZE_MAX)
	{
		close(fd);
		pack_fail("cannot read it");
	}
	void *mapping = mmap(NULL, (size_t)status.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
	close(fd);
	if (mapping == MAP_FAILED)
		pack_fail("cannot map it");
	const char *reason = pack_validate(mapping, (size_t)status.st_size, false);
	if (reason)
		pack_fail(reason);
	pack_data = mapping;
	pack_size = (size_t)status.st_size;
	pack_count = u32(pack_data + 12);
	pack_verified = calloc(pack_count + 1, sizeof(*pack_verified));
	if (!pack_verified)
		abort();
	char id[65];
	digest_hex(pack_data + 32, 32, id);
	SDL_Log("Pack %s: %u entries, %zu bytes, content id %s", path, pack_count, pack_size, id);
}

static const Uint8 *lookup(const char *name)
{
	Uint8 key[NAME_SIZE] = { 0 };
	const size_t length = strlen(name);
	if (!pack_data || !length || length >= NAME_SIZE)
		return NULL;
	memcpy(key, name, length);
	unsigned int low = 0, high = pack_count;
	while (low < high)
	{
		const unsigned int mid = low + (high - low) / 2;
		const int order = memcmp(entry_at(pack_data, mid), key, NAME_SIZE);
		if (!order)
			return entry_at(pack_data, mid);
		if (order < 0)
			low = mid + 1;
		else
			high = mid;
	}
	return NULL;
}

const PackEntry *pack_find(const char *name, unsigned int kind)
{
	const Uint8 *entry = lookup(name);
	if (!entry || u32(entry + 32) != kind)
		return NULL;
	const unsigned int index = (unsigned int)((entry - entry_at(pack_data, 0)) / ENTRY_SIZE);
	if (!pack_verified[index])
	{
		const Uint64 start = diagnostics_enabled ? SDL_GetTicksNS() : 0;
		if (!entry_crc_matches(pack_data, entry))
		{
			char what[64];
			snprintf(what, sizeof(what), "%s fails its CRC-32", name);
			pack_fail(what);
		}
		pack_verified[index] = true;
		if (diagnostics_enabled)
			SDL_Log("Pack %s: %u bytes verified in %.3f ms", name, u32(entry + 40), (SDL_GetTicksNS() - start) / 1e6);
	}
	return (const PackEntry *)entry;
}

const Uint8 *pack_bytes(const PackEntry *entry, size_t *size)
{
	const Uint8 *bytes = (const Uint8 *)entry;
	*size = u32(bytes + 40);
	return pack_data + u32(bytes + 36);
}

bool pack_has(const char *name)
{
	return lookup(name) != NULL;
}

bool pack_sha256(const char *name, Uint8 result[32])
{
	const PackEntry *entry = pack_find(name, PACK_RAW);
	if (!entry)
		return false;
	size_t size;
	const Uint8 *bytes = pack_bytes(entry, &size);
	Digest digest;
	digest_init(&digest, 256);
	digest_update(&digest, bytes, size);
	digest_final(&digest, result);
	return true;
}

FILE *pack_fopen(const char *name)
{
	const PackEntry *entry = pack_find(name, PACK_RAW);
	if (!entry)
		return NULL;
	size_t size;
	const Uint8 *bytes = pack_bytes(entry, &size);
	// fmemopen rejects an empty buffer.
	FILE *file = size ? fmemopen((void *)bytes, size, "rb") : fopen("/dev/null", "rb");
	if (!file)
		pack_fail("cannot open a stream over an entry");
	return file;
}

FILE *pack_fopen_die(const char *name)
{
	FILE *file = pack_fopen(name);
	if (!file)
	{
		char what[64];
		snprintf(what, sizeof(what), "%s is missing", name);
		pack_fail(what);
	}
	return file;
}
