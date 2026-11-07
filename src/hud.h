#ifndef HUD_H
#define HUD_H

#include "opentyr.h"

// The wide camera's HUD (hud_layout.h layouts, hud2046.hd2 art). Its columns live in the wide display's retained HUD and
// stay current under both cameras, so a camera switch needs no redraw; it reads simulation state and never writes it.
bool hud_art_ready(void);
void hud_begin_level(void);
// Redraws changed column elements; once per gameplay tick.
void hud_update(void);
// Overlays over the wide playfield, after the camera's copy, in present scope.
void hud_draw_overlays(void);
void hud_message(const char *text);
// A centred message in the wide message strip while a modal screen draws over the wide display.
void hud_modal_message(const char *text);
void hud_boss_bars(unsigned int bars, const unsigned int *armor, const unsigned int *flash);
// Classic playfield overlays a camera hides: the wide camera draws its own; crop gates hide every overlay.
void hud_classic_overlay_begin(bool banner);
void hud_classic_overlay_end(void);

#endif
