#ifndef HD_ASSETS_H
#define HD_ASSETS_H

#include "render.h"

#include <stdio.h>

// The wide view's UI art and map edges still come from the --hd overlay, the data directory's hd/ folder or the data
// directory; every other image is in the resource pack.
extern const char *hd_overlay_dir;
typedef struct { Uint16 block, slot, width, height; } HDUiPiece;
// Loads indexed kind-8 art with matching manifest identity, exact pieces and CONTENT_OVERRIDE flags; rejects the whole file on failure.
bool hd_ui_load(const char *name, const Uint8 identity[32], const HDUiPiece *pieces, unsigned int count, RenderImage *images);
FILE *hd_companion_open(const char *name);

#endif
