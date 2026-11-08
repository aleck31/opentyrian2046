#ifndef WIDE_POLISH_H
#define WIDE_POLISH_H

#include "render.h"
#include "sprite.h"

// Display-only polish of the wide view (ADR 0002): margin haze, shot tails and the small-enemy fade-in. Nothing here
// writes simulation state or consumes RNG, and nothing draws inside the classic crop.

// Setup -> Graphics -> Haze, saved in the cfg; on by default.
extern bool haze_setting;
// Whether the present copy into `target` hazes the wide playfield outside the classic crop.
bool haze_active(const RenderTarget *target);
// Lowers by two brightness steps the pixels of display row `y` in [x, x + w), all physical subrows.
void haze_span(RenderTarget target, int y, int x, int w);
Uint8 haze_index(Uint8 index);

// A shot culled by its simulation rule outside the classic crop keeps a display-only copy that moves on at its last
// velocity until it leaves the wide camera; tails draw as hidden commands, so only outside the crop.
void shot_tail_add(int x, int y, int vx, int vy, Sprite2_array *sheet, unsigned int index);
// Advances the tails once per gameplay tick and draws them on `surface`.
void shot_tails_tick(SDL_Surface *surface);
void shot_tails_clear(void);

#endif
