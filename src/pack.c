#include "pack.h"

#include "diagnostics.h"
#include "digest.h"
#include "file.h"
#include "video.h"

#include <assert.h>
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

void pack_locate(const char **path, Uint64 *offset, Uint64 *length)
{
	static char buffer[1024];
	const char *environment = getenv("OPENTYRIAN_PACK"), *range = getenv("OPENTYRIAN_PACK_RANGE");
	*offset = *length = 0;
	if (pack_path)
		*path = pack_path;
	else if (environment)
	{
		*path = environment;
		unsigned long long start, size;
		char extra;
		if (range && (sscanf(range, "%llu:%llu%c", &start, &size, &extra) != 2 || !size))
			pack_fail("OPENTYRIAN_PACK_RANGE is not offset:length");
		if (range)
			*offset = start, *length = size;
	}
	else if (*data_dir() && snprintf(buffer, sizeof(buffer), "%s/tyrian2046.pak", data_dir()) < (int)sizeof(buffer))
		*path = buffer;
	else
		*path = NULL;
}

void pack_open(const char *path, Uint64 offset, Uint64 length)
{
	const Uint64 start = SDL_GetTicksNS();
	if (!path)
		pack_fail("not found");
	const int fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		pack_fail("cannot open it");
	struct stat status;
	const bool sized = !fstat(fd, &status) && status.st_size > 0 && offset < (Uint64)status.st_size;
	if (sized && !length)
		length = status.st_size - offset;
	if (!sized || length > (Uint64)status.st_size - offset || length > SIZE_MAX / 2)
	{
		close(fd);
		pack_fail("cannot read it");
	}
	// A pack inside an APK starts anywhere; the mapping starts at the page at or below it.
	const Uint64 page = (Uint64)sysconf(_SC_PAGESIZE), base = offset / page * page;
	Uint8 *mapping = mmap(NULL, (size_t)(length + offset - base), PROT_READ, MAP_PRIVATE, fd, (off_t)base);
	close(fd);
	if (mapping == MAP_FAILED)
		pack_fail("cannot map it");
	const char *reason = pack_validate(mapping + (offset - base), (size_t)length, false);
	if (reason)
		pack_fail(reason);
	pack_data = mapping + (offset - base);
	pack_size = (size_t)length;
	pack_count = u32(pack_data + 12);
	pack_verified = calloc(pack_count + 1, sizeof(*pack_verified));
	if (!pack_verified)
		abort();
	char id[65];
	digest_hex(pack_data + 32, 32, id);
	SDL_Log("Pack %s: %u entries, %zu bytes, content id %s, opened in %.3f ms", path, pack_count, pack_size, id, (SDL_GetTicksNS() - start) / 1e6);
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

enum { BANK_HEADER = 40, RECORD_SIZE = 20 };

static size_t round_up(size_t value, size_t alignment)
{
	return (value + alignment - 1) / alignment * alignment;
}

static const Uint8 *bank_records(const PackBank *bank)
{
	return bank->data + round_up(BANK_HEADER + 2 * (size_t)bank->groups, 4);
}

static bool planes_valid(Uint32 offset, size_t length, bool present, size_t start, size_t size)
{
	if (!present)
		return offset == 0;
	return offset >= start && offset % ALIGNMENT == 0 && offset <= size && length <= size - offset;
}

static const char *bank_check(const Uint8 *data, size_t size)
{
	if (size < BANK_HEADER)
		return "truncated header";
	const Uint32 count = u32(data + 32);
	const unsigned int groups = u16(data + 36);
	if (!groups || u16(data + 38))
		return "invalid header";
	const size_t records = round_up(BANK_HEADER + 2 * (size_t)groups, 4);
	if (records > size || count > (size - records) / RECORD_SIZE)
		return "truncated records";
	const size_t planes = round_up(records + (size_t)RECORD_SIZE * count, ALIGNMENT);
	if (planes > size)
		return "truncated records";
	Uint32 previous = 0;
	for (Uint32 i = 0; i < count; ++i)
	{
		const Uint8 *record = data + records + (size_t)RECORD_SIZE * i;
		const unsigned int group = u16(record), slot = u16(record + 2), flags = record[8];
		const Uint32 key = (Uint32)group << 16 | slot;
		const size_t pixels = (size_t)u16(record + 4) * u16(record + 6);
		if (i && key <= previous)
			return "records not sorted";
		if (group >= groups || slot > u16(data + BANK_HEADER + 2 * group))
			return "record outside its group";
		if (!pixels || flags & ~(PACK_BLANK | PACK_AUTHORED | PACK_HD | PACK_CLASSIC) || !(flags & (PACK_HD | PACK_CLASSIC)) || record[9] > 2)
			return "invalid record";
		if (!planes_valid(u32(record + 12), 2 * pixels, flags & PACK_CLASSIC, planes, size) ||
		    !planes_valid(u32(record + 16), 8 * pixels, flags & PACK_HD, planes, size))
			return "planes outside the bank";
		previous = key;
	}
	return NULL;
}

bool pack_bank(const char *name, PackBank *bank)
{
	const PackEntry *entry = pack_find(name, PACK_IMAGES);
	if (!entry)
		return false;
	size_t size;
	const Uint8 *data = pack_bytes(entry, &size);
	const char *reason = bank_check(data, size);
	if (reason)
	{
		char what[96];
		snprintf(what, sizeof(what), "%s: %s", name, reason);
		pack_fail(what);
	}
	*bank = (PackBank){ entry, data, data, u32(data + 32), u16(data + 36) };
	return true;
}

unsigned int pack_bank_slots(const PackBank *bank, unsigned int group)
{
	return group < bank->groups ? u16(bank->data + BANK_HEADER + 2 * group) : 0;
}

void pack_image_at(const PackBank *bank, unsigned int index, PackImage *record)
{
	assert(index < bank->records);
	const Uint8 *r = bank_records(bank) + (size_t)RECORD_SIZE * index;
	*record = (PackImage){ u16(r), u16(r + 2), u16(r + 4), u16(r + 6), r[8], r[9], (Sint8)r[10], (Sint8)r[11], u32(r + 12), u32(r + 16) };
}

bool pack_image(const PackBank *bank, unsigned int group, unsigned int slot, PackImage *record)
{
	const Uint32 key = (Uint32)group << 16 | slot;
	unsigned int low = 0, high = bank->records;
	while (low < high)
	{
		const unsigned int mid = low + (high - low) / 2;
		const Uint8 *r = bank_records(bank) + (size_t)RECORD_SIZE * mid;
		const Uint32 candidate = (Uint32)u16(r) << 16 | u16(r + 2);
		if (candidate == key)
		{
			pack_image_at(bank, mid, record);
			return true;
		}
		if (candidate < key)
			low = mid + 1;
		else
			high = mid;
	}
	return false;
}

bool pack_contains(const void *pointer)
{
	const Uint8 *p = pointer;
	return pack_data && p >= pack_data && p < pack_data + pack_size;
}

void pack_bind_report(const char *name, unsigned int images, Uint64 start)
{
	if (diagnostics_enabled)
		SDL_Log("Pack %s: %u records bound in %.3f ms", name, images, (SDL_GetTicksNS() - start) / 1e6);
}

void pack_image_bind(RenderImage *image, const PackBank *bank, const PackImage *record)
{
	const size_t pixels = (size_t)record->width * record->height, physical = 4 * pixels;
	const Uint8 *hd = record->flags & PACK_HD ? bank->data + record->hd : NULL;
	if (record->flags & PACK_CLASSIC)
	{
		const Uint8 *classic = bank->data + record->classic;
		render_image_init(image, record->width, record->height, classic, classic + pixels);
	}
	else
		render_image_wrap(image, 2 * record->width, 2 * record->height, hd);
	if (hd)
	{
		image->hd_pixels = hd;
		image->hd_coverage = hd + physical;
	}
	image->authored = record->flags & PACK_AUTHORED;
}

bool pack_ui(const char *name, const Uint8 identity[32], const PackPiece *pieces, unsigned int count, RenderImage *images)
{
	PackBank bank;
	PackImage record;
	const char *reason = "missing";
	if (!pack_bank(name, &bank))
		goto invalid;
	reason = "identity";
	if (memcmp(bank.identity, identity, 32))
		goto invalid;
	reason = "piece set";
	if (bank.records != count)
		goto invalid;
	for (unsigned int i = 0; i < count; ++i)
		if (!pack_image(&bank, pieces[i].block, pieces[i].slot, &record) || record.width != pieces[i].width ||
		    record.height != pieces[i].height || record.flags != (PACK_AUTHORED | PACK_HD))
			goto invalid;
	for (unsigned int i = 0; i < count; ++i)
	{
		pack_image(&bank, pieces[i].block, pieces[i].slot, &record);
		pack_image_bind(&images[i], &bank, &record);
	}
	SDL_Log("UI art %s: %u pieces", name, count);
	return true;
invalid:
	SDL_Log("UI art %s rejected: %s", name, reason);
	return false;
}

const Uint8 *pack_content_id(void)
{
	return pack_data + 32;
}

#ifdef OPENTYRIAN_DEV_HARNESS
const Uint8 *pack_mapped(size_t *size)
{
	*size = pack_size;
	return pack_data;
}

bool pack_entry(unsigned int index, const char **name, unsigned int *kind)
{
	if (!pack_data || index >= pack_count)
		return false;
	*name = (const char *)entry_at(pack_data, index);
	*kind = u32(entry_at(pack_data, index) + 32);
	return true;
}
#endif
