#ifndef PACK_H
#define PACK_H

#include "opentyr.h"
#include "render.h"

#include <stdio.h>

// tyrian2046.pak: all game content, mapped read-only. Little-endian; a 64-byte
// header, then a table of 48-byte entries sorted by name, then 16-byte aligned payloads.
enum { PACK_FORMAT = 1, PACK_RAW = 1, PACK_IMAGES = 2 };
enum { PACK_BLANK = 1, PACK_AUTHORED = 2, PACK_HD = 4, PACK_CLASSIC = 8 };

typedef struct PackEntry PackEntry;
// An image bank: identity, then the slot count of each group, then records sorted by (group, slot), then planes.
typedef struct { const PackEntry *entry; const Uint8 *data, *identity; unsigned int records, groups; } PackBank;
/* One record. Classic planes are w*h indices then w*h coverage (0/1); HD planes are 4*w*h indices then 4*w*h coverage
 * (0/255); offsets are relative to the bank's start. Frame tables give a span (cells per side) and a drawing offset. */
typedef struct { Uint16 group, slot, width, height; Uint8 flags, span; Sint8 dx, dy; Uint32 classic, hd; } PackImage;
// A UI art piece: its group, slot and logical size.
typedef struct { Uint16 block, slot, width, height; } PackPiece;

extern const char *pack_path;

// --pack=FILE, else OPENTYRIAN_PACK with OPENTYRIAN_PACK_RANGE=offset:length (Android: the pack stored in the APK), else
// tyrian2046.pak in the data directory.
void pack_locate(const char **path, Uint64 *offset, Uint64 *length);
// Maps [offset, offset + length) of `path` read-only (length 0: to the end) and checks the pack's header, table and
// bounds; stops the game on failure.
void pack_open(const char *path, Uint64 offset, Uint64 length);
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
// The image bank `name`, its layout checked; false when absent. A damaged bank stops the game.
bool pack_bank(const char *name, PackBank *bank);
unsigned int pack_bank_slots(const PackBank *bank, unsigned int group);
// The record at (group, slot); false when the bank has none.
bool pack_image(const PackBank *bank, unsigned int group, unsigned int slot, PackImage *record);
// Record `index` in (group, slot) order.
void pack_image_at(const PackBank *bank, unsigned int index, PackImage *record);
// Whether `pointer` lies inside the pack's mapping.
bool pack_contains(const void *pointer);
// Classic planes expanded to 2x on the heap, HD planes borrowed from the mapping; without classic planes the HD planes
// serve as both.
void pack_image_bind(RenderImage *image, const PackBank *bank, const PackImage *record);
// UI art bank `name` into `images`: its identity must equal `identity` and it must hold exactly these pieces, all
// authored with HD planes only; false, logged, otherwise.
bool pack_ui(const char *name, const Uint8 identity[32], const PackPiece *pieces, unsigned int count, RenderImage *images);
// With OPENTYRIAN_PROFILE, logs how long reading and binding `images` records of `name` took since `start` (SDL_GetTicksNS).
void pack_bind_report(const char *name, unsigned int images, Uint64 start);
#ifdef OPENTYRIAN_DEV_HARNESS
// The mapped pack.
const Uint8 *pack_mapped(size_t *size);
// The name and kind of table entry `index`; false past the last.
bool pack_entry(unsigned int index, const char **name, unsigned int *kind);
#endif
// The open pack's content id, 32 bytes.
const Uint8 *pack_content_id(void);
// One message box naming `what`, then exit.
void pack_fail(const char *what);
// zlib/IEEE CRC-32.
Uint32 pack_crc32(const void *data, size_t size);

#endif
