#ifndef WIDE_POLISH_H
#define WIDE_POLISH_H

#include "render.h"
#include "sprite.h"

// Display-only polish of the wide view (ADR 0002): margin haze, shot tails, the small-enemy fade-in and pickup glows.
// Nothing here writes simulation state or consumes RNG; only pickup glows draw inside the classic crop.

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

// Pulsing emitted light, drawn just before the sprite, around static pickups: weapon and sidekick capsules and the
// value-30000 balls glow in their own art's background hue, special capsules cycle through the capsule hues, armour
// repair gets a round red halo, static cash a gold glow, superbombs and the HOT DOG an orange under-glow. The light
// only lightens what lies behind it. Pickups whose graphics animate get none.
// pickup_glows_classify reads the level's enemy data at level start; pickup_glows_tick advances the display-only
// pulse once per gameplay tick; pickup_glow_draw records the glow of one cell, of a 2x2 enemy's four cells, or of the
// pickup `piece` drawn in their place (pickupFrames).
void pickup_glows_classify(void);
void pickup_glows_tick(void);
void pickup_glow_draw(SDL_Surface *surface, int x, int y, unsigned int enemy_type, bool large, const Sprite2_array *sheet,
                      unsigned int index, const RenderImage *piece);
// A death's capsule (drop_lost_level) flashes so it stands out: lit, DEATH_DROP_FLASH brightness steps up, for half of
// every 12 gameplay ticks. Display only.
enum { DEATH_DROP_FLASH = 6 };
bool death_drop_lit(void);
// Drops a consumed glow command's reference to its cached field.
typedef struct GlowMask GlowMask;
void pickup_glow_release(GlowMask *mask);

#endif
