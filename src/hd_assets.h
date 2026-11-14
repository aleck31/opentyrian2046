#ifndef HD_ASSETS_H
#define HD_ASSETS_H

#include "render.h"

#include <stdio.h>

typedef struct HDBank HDBank;
extern bool hd_art_enabled;
extern const char *hd_overlay_dir;
// The companion of original `name` in `source_dir`, or of the pack's raw entry when `source_dir` is NULL.
HDBank *hd_bank_open(const char *source_dir, const char *name, unsigned int kind);
typedef struct { Uint16 block, slot, width, height; } HDUiPiece;
// Loads indexed kind-8 art with matching manifest identity, exact pieces and CONTENT_OVERRIDE flags; rejects the whole file on failure.
bool hd_ui_load(const char *name, const Uint8 identity[32], const HDUiPiece *pieces, unsigned int count, RenderImage *images);
// Opens a remaster companion file from the --hd overlay, the data directory's hd/ folder or the data directory.
FILE *hd_companion_open(const char *name);
void hd_bank_close(HDBank *bank);
bool hd_bank_apply(HDBank *bank, unsigned int block, unsigned int slot, RenderImage *image);

#endif
