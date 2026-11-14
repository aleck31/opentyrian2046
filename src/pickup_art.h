#ifndef PICKUP_ART_H
#define PICKUP_ART_H

#include "render.h"
#include "sprite.h"

/* SVG redraws of the cash pickups (pickups2046.hd2): every spriteSheet11 frame of a coin, gem,
 * crystal, fruit or treasure has a 24x28 piece. A 1x1 item's piece shows it at 1.5 times its size, a 2x2 item's piece
 * replaces its four cells at their size; both draw at the cell's top-left minus (6, 7), centred on the original.
 * Display only, with HD art on; without the file, or with Art: Classic, pickups keep their original look. */

// The piece for frame `slot` (1-based) of `sheet`, or NULL; `large` says whether it replaces a 2x2 enemy's four cells.
const RenderImage *pickup_art_piece(const Sprite2_array *sheet, unsigned int slot, bool *large);
#ifdef OPENTYRIAN_DEV_HARNESS
// Visits every loaded piece with its spriteSheet11 slot and size class.
void pickup_art_each(void (*visit)(unsigned int slot, bool large, const RenderImage *image));
#endif

#endif
