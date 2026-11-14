#ifndef PACK_H
#define PACK_H

#include "opentyr.h"

#include <stdio.h>

// tyrian2046.pak: all game content, mapped read-only. Little-endian; a 64-byte
// header, then a table of 48-byte entries sorted by name, then 16-byte aligned payloads.
enum { PACK_FORMAT = 1, PACK_RAW = 1, PACK_IMAGES = 2 };

typedef struct PackEntry PackEntry;

extern const char *pack_path;

// --pack=FILE, else tyrian2046.pak in the data directory.
const char *pack_locate(void);
// Maps the pack and checks its header, table and bounds; stops the game on failure.
void pack_open(const char *path);
// The reason `data` is not a valid pack, or NULL; `payloads` also checks every entry's CRC-32.
const char *pack_validate(const Uint8 *data, size_t size, bool payloads);
// The entry of that kind, its CRC-32 checked on first use, or NULL when absent; a CRC failure stops the game.
const PackEntry *pack_find(const char *name, unsigned int kind);
const Uint8 *pack_bytes(const PackEntry *entry, size_t *size);
bool pack_has(const char *name);
// SHA-256 of a raw entry; false when absent.
bool pack_sha256(const char *name, Uint8 result[32]);
// A raw entry as a read-only stream over the mapping, or NULL when absent; the _die variant stops the game.
FILE *pack_fopen(const char *name);
FILE *pack_fopen_die(const char *name);
// One message box naming `what`, then exit.
void pack_fail(const char *what);
// zlib/IEEE CRC-32.
Uint32 pack_crc32(const void *data, size_t size);

#endif
