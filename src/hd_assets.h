#ifndef HD_ASSETS_H
#define HD_ASSETS_H

#include "render.h"

#include <stdio.h>

typedef struct HDBank HDBank;
extern bool hd_art_enabled;
extern const char *hd_overlay_dir;
HDBank *hd_bank_open(const char *source_dir, const char *name, unsigned int kind);
// Opens a remaster companion file from the --hd overlay, the data directory's hd/ folder or the data directory.
FILE *hd_companion_open(const char *name);
void hd_bank_close(HDBank *bank);
bool hd_bank_apply(HDBank *bank, unsigned int block, unsigned int slot, RenderImage *image);

#endif
