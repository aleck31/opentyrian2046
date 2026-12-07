#include "hud.h"

#include "config.h"
#include "dev_harness.h"
#include "display_list.h"
#include "episodes.h"
#include "fonthand.h"
#include "pack.h"
#include "helptext.h"
#include "mainint.h"
#include "network.h"
#include "player.h"
#include "sprite.h"
#include "tyrian2.h"
#include "varz.h"
#include "vga256d.h"
#include "view.h"

#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *name; Uint16 block, slot, width, height; } HudPiece;
typedef enum
{
	HUD_ART, HUD_BAR, HUD_SEGMENTS, HUD_PIPS, HUD_LAMPS, HUD_SIDEKICK, HUD_ICON, HUD_ICONS, HUD_NUMBER, HUD_WEAPON, HUD_LEDS
} HudKind;
typedef enum
{
	HUD_VALUE_NONE, HUD_VALUE_POWER, HUD_VALUE_SHIELD, HUD_VALUE_ARMOR, HUD_VALUE_WEAPON_POWER, HUD_VALUE_WEAPON_MODE,
	HUD_VALUE_CHARGE, HUD_VALUE_SIDEKICK_LEVEL, HUD_VALUE_SPECIAL, HUD_VALUE_SUPERBOMBS, HUD_VALUE_LIVES, HUD_VALUE_CASH,
	HUD_VALUE_WEAPON
} HudValue;
// HudElement.when: drawn in every game, only in one-player arcade, or everywhere else.
enum { HUD_ALWAYS, HUD_ARCADE_ONLY, HUD_NOT_ARCADE };
// Positions and sizes are half units, which are physical pixels of the density-2 wide display.
typedef struct
{
	const char *id;
	Uint8 kind, value, player, slot;
	Sint16 x, y, w, h;
	Sint8 piece, warning;
	Uint8 colour, colour_off, colour_on, count;
	Uint16 sprite;
	Uint8 when, cell_w, cell_h, gap, per_row, count_from, minus, advance;
} HudElement;
typedef struct { Sint16 x, y, w, h; } HudRect;
typedef struct
{
	HudRect strip_cap_left, strip_cap_right, message_strip, message_text, level_name, warning_text,
	        insert_coin, boss_bar, level_timer;
} HudOverlays;

#include "hud_layout.h"

enum { UNIT = 2, MAX_ELEMENTS = 64, LEVEL_NAME_TICKS = 100 };
// Generator power 0..900 shows as levels 0..90, scaled to the well's rows.
enum { POWER_LEVELS = 90 };
// A count of zero greys its icon: hue 0, this many brightness steps darker.
enum { EMPTY_GREY = -2 };
// The unlit LCD colour (the power track's): the dash of an empty sidekick plate.
enum { LCD_UNLIT = 0x22 };

static RenderImage pieces[HUD_PIECE_COUNT];
static bool art_tried, art_loaded;
static int digit_piece, cap_left_piece, cap_right_piece, lamp_lit_piece, lamp_unlit_piece, rear_empty_piece, special_empty_piece;
// Each weapon port's capsule cell in spriteSheet10 (0 when the weapon never drops as a capsule), from the episode's items.
static Uint16 capsule_cell[PORT_NUM + 1];

static int piece_named(const char *name)
{
	for (int i = 0; i < HUD_PIECE_COUNT; ++i)
		if (!strcmp(hud_pieces[i].name, name))
			return i;
	return -1;
}
static SDL_Surface *base;
static const HudElement *elements;
static size_t element_count;
static const HudOverlays *overlays;
static bool two_player_layout, arcade_lives, composed;
static Uint64 cache[MAX_ELEMENTS];
static bool cached[MAX_ELEMENTS];
// Sidekick sprites composed into their element's window, rebuilt when the sidekick changes.
static RenderImage sidekick_window[MAX_ELEMENTS];
static unsigned int sidekick_window_id[MAX_ELEMENTS];
static char message[256];
static unsigned int level_name_ticks;
static unsigned int boss_count, boss_armor[2], boss_flash[2];

/* Armour against this ship's maximum, initial_armor (ships[].dmg, set by JE_getShipInfo) under clamp_armor's cap,
 * which Nort Ship and The Stalker 21.126 (30) exceed. High above a half (2a > max), low below a quarter (4a < max). */
enum { ARMOR_CAP = 28 };
typedef enum { ARMOR_HIGH, ARMOR_MID, ARMOR_LOW } ArmorLevel;
// A low bar alternates with black in halves of FLASH_TICKS gameplay ticks (about 1.9 Hz), lit from the tick the first
// bar goes low; flash_ticks counts those ticks and is 0 while no bar is low.
enum { FLASH_TICKS = 9 };
static unsigned int flash_ticks;
// A charge that fills blinks unlit in alternate halves of CHARGE_BLINK_TICKS gameplay ticks, CHARGE_BLINKS halves in all,
// then stays lit; charge_blink_ticks counts them down.
enum { CHARGE_BLINK_TICKS = 4, CHARGE_BLINKS = 6 };
static unsigned int charge_blink_ticks;
static JE_byte last_charge;
// The WARNING overlay's colour: the classic warningCol cycle (tyrian2.c) run while the wide warning shows.
static Uint8 strip_colour = 120;
static int strip_change = 1;

bool hud_art_ready(void)
{
	if (!art_tried)
	{
		art_tried = true;
		PackPiece expected[HUD_PIECE_COUNT];
		for (unsigned int i = 0; i < HUD_PIECE_COUNT; ++i)
			expected[i] = (PackPiece){ hud_pieces[i].block, hud_pieces[i].slot, hud_pieces[i].width, hud_pieces[i].height };
		digit_piece = piece_named("digit_0");
		cap_left_piece = piece_named("strip_cap_left");
		cap_right_piece = piece_named("strip_cap_right");
		lamp_lit_piece = piece_named("lamp_small_lit");
		lamp_unlit_piece = piece_named("lamp_small_unlit");
		rear_empty_piece = piece_named("icon_rear_empty");
		special_empty_piece = piece_named("icon_special_empty");
		for (int d = 1; d < 10; ++d)
			assert(piece_named((char[]){ 'd', 'i', 'g', 'i', 't', '_', (char)('0' + d), 0 }) == digit_piece + d);
		art_loaded = digit_piece >= 0 && cap_left_piece >= 0 && cap_right_piece >= 0 && lamp_lit_piece >= 0 && lamp_unlit_piece >= 0 &&
		             rear_empty_piece >= 0 && special_empty_piece >= 0 &&
		             pack_ui("ui/hud2046", HUD_ART_IDENTITY, expected, HUD_PIECE_COUNT, pieces);
	}
	return art_loaded;
}

/* --- density-2 drawing on the wide display, recorded into its retained HUD or, in present scope, the frame --- */

static RenderBox physical_box(int px, int py, int pw, int ph)
{
	return (RenderBox){ px / UNIT, py / UNIT, (px + pw + UNIT - 1) / UNIT, (py + ph + UNIT - 1) / UNIT };
}

static void fill_now(RenderTarget target, int px, int py, int pw, int ph, Uint8 color)
{
	render_fill_physical(target, px - target.origin.x * target.scale, py - target.origin.y * target.scale, pw, ph, color);
}

static void replay_fill(const RenderCommand *command, RenderTarget *target, RenderTarget *source)
{
	fill_now(*target, command->args[0], command->args[1], command->args[2], command->args[3], (Uint8)command->args[4]);
}

static void hud_fill(int px, int py, int pw, int ph, Uint8 color)
{
	if (pw <= 0 || ph <= 0)
		return;
	const int args[] = { px, py, pw, ph, color };
	if (!display_list_record_layers(RENDER_OP_HUD_FILL, replay_fill, RENDER_LAYER_WIDE, RENDER_LAYER_WIDE, args, COUNTOF(args), false, physical_box(px, py, pw, ph)))
		fill_now(*render_target_ref(wide_display), px, py, pw, ph, color);
}

// Copies density-2 pixel rectangle (px, py, pw, ph) between two surfaces of the wide canvas's geometry.
static void copy_now(RenderTarget target, RenderTarget source, int px, int py, int pw, int ph)
{
	assert(target.scale == 2 && source.scale == 2 && target.width == source.width && target.height == source.height);
	px -= target.origin.x * target.scale;
	py -= target.origin.y * target.scale;
	const int x0 = MAX(0, px), y0 = MAX(0, py);
	const int x1 = MIN(px + pw, target.width * target.scale), y1 = MIN(py + ph, target.height * target.scale);
	for (int y = y0; y < y1; ++y)
		memcpy(target.pixels + (size_t)y * target.physical_pitch + x0, source.pixels + (size_t)y * source.physical_pitch + x0, x1 - x0);
}

static void replay_copy(const RenderCommand *command, RenderTarget *target, RenderTarget *source)
{
	copy_now(*target, *source, command->args[0], command->args[1], command->args[2], command->args[3]);
}

// Erases a column rectangle back to the composed art.
static void hud_restore(int px, int py, int pw, int ph)
{
	if (pw <= 0 || ph <= 0)
		return;
	const int args[] = { px, py, pw, ph };
	if (!display_list_record_layers(RENDER_OP_HUD_COPY, replay_copy, RENDER_LAYER_WIDE, render_layer_of(base), args, COUNTOF(args), false, physical_box(px, py, pw, ph)))
		copy_now(*render_target_ref(wide_display), *render_target_ref(base), px, py, pw, ph);
}

static void replay_blit(const RenderCommand *command, RenderTarget *target, RenderTarget *source)
{
	render_blit_physical(*target, command->blit.x, command->blit.y, &command->blit.planes, command->blit.effect, command->blit.hue, command->blit.value);
}

static void hud_image(int px, int py, const RenderImage *image, RenderEffect effect, Uint8 hue, Sint8 value)
{
	if (!image->pixels)
		return;
	RenderCommand *command = display_list_record_layers(RENDER_OP_HUD_BLIT, replay_blit, RENDER_LAYER_WIDE, RENDER_LAYER_WIDE, NULL, 0, false,
		physical_box(px, py, image->width, image->height));
	if (command)
	{
		command->blit.x = px;
		command->blit.y = py;
		command->blit.effect = effect;
		command->blit.hue = hue;
		command->blit.value = value;
		command->blit.planes = render_planes_retain(image, 2);
		return;
	}
	const bool hd = image->hd_pixels != NULL;
	const RenderPlanes planes = { hd ? image->hd_pixels : image->pixels, NULL, image->width, image->height, hd };
	render_blit_physical(*render_target_ref(wide_display), px, py, &planes, effect, hue, value);
}

static const RenderImage *sprite_image(unsigned int table, unsigned int index)
{
	return index < sprite_table[table].count && sprite_exists(table, index) ? &sprite(table, index)->image : NULL;
}

static const RenderImage *sprite2_image(const Sprite2_array *sheet, unsigned int index)
{
	return index > 0 && index <= sheet->count ? &sheet->images[index - 1] : NULL;
}

// The tiny font at density-2 pixels, coloured like JE_outText; `shade` adds JE_textShade's black outline.
static void hud_text(int px, int py, const char *text, Uint8 bank, int brightness, bool shade)
{
	if (shade)
	{
		static const int offsets[][2] = { { -UNIT, 0 }, { UNIT, 0 }, { 0, -UNIT }, { 0, UNIT } };
		for (unsigned int i = 0; i < COUNTOF(offsets); ++i)
			hud_text(px + offsets[i][0], py + offsets[i][1], text, 0, -1, false);
	}
	for (const char *c = text; *c; ++c)
	{
		if (*c == ' ')
		{
			px += 6 * UNIT;
			continue;
		}
		const int id = font_ascii[(unsigned char)*c];
		const RenderImage *glyph = id >= 0 ? sprite_image(TINY_FONT, id) : NULL;
		if (!glyph)
			continue;
		if (brightness >= 0)
			hud_image(px, py, glyph, RENDER_HV_UNSAFE, bank << 4, brightness);
		else
			hud_image(px, py, glyph, RENDER_BLACK, 0, 0);
		px += glyph->width + UNIT;
	}
}

// hud_text's width without its shade.
static int hud_text_width(const char *text)
{
	int width = 0;
	for (const char *c = text; *c; ++c)
	{
		const int id = font_ascii[(unsigned char)*c];
		const RenderImage *glyph = *c == ' ' || id < 0 ? NULL : sprite_image(TINY_FONT, id);
		width += *c == ' ' ? 6 * UNIT : glyph ? glyph->width + UNIT : 0;
	}
	return MAX(width - UNIT, 0);
}

static void hud_sprite2x2(int px, int py, const Sprite2_array *sheet, unsigned int index)
{
	const unsigned int cells[] = { index, index + 1, index + 19, index + 20 };
	for (unsigned int i = 0; i < 4; ++i)
	{
		const RenderImage *cell = sprite2_image(sheet, cells[i]);
		if (cell)
			hud_image(px + (i & 1) * 12 * UNIT, py + (i >> 1) * 14 * UNIT, cell, RENDER_COPY, 0, 0);
	}
}

/* --- static composition --- */

static bool shown(const HudElement *e)
{
	return e->when == HUD_ALWAYS || (e->when == HUD_ARCADE_ONLY) == arcade_lives;
}

static void compose(void)
{
	const bool two = twoPlayerMode && !galagaMode;
	two_player_layout = two;
	arcade_lives = onePlayerAction;
	elements = two ? hud_wide_2p_elements : hud_wide_1p_elements;
	element_count = two ? COUNTOF(hud_wide_2p_elements) : COUNTOF(hud_wide_1p_elements);
	overlays = two ? &hud_wide_2p_overlays : &hud_wide_1p_overlays;
	assert(element_count <= MAX_ELEMENTS);
	if (!base)
		base = render_create_target(WIDE_UI_WIDTH, WIDE_UI_HEIGHT, 2);
	RenderTarget target = *render_target_ref(base);
	SDL_FillSurfaceRect(base, NULL, 0);
	for (size_t i = 0; i < element_count; ++i)
	{
		const HudElement *e = &elements[i];
		if (e->kind != HUD_ART || !shown(e))
			continue;
		const RenderImage *image = &pieces[e->piece];
		const RenderPlanes planes = { image->hd_pixels, NULL, image->width, image->height, true };
		render_blit_physical(target, e->x, e->y, &planes, RENDER_COPY, 0, 0);
	}
	const int column = WIDE_COLUMN_WIDTH * UNIT;
	hud_restore(0, 0, column, WIDE_UI_HEIGHT * UNIT);
	hud_restore((WIDE_UI_WIDTH - WIDE_COLUMN_WIDTH) * UNIT, 0, column, WIDE_UI_HEIGHT * UNIT);
	memset(cached, 0, sizeof(cached));
	for (size_t i = 0; i < MAX_ELEMENTS; ++i)
		if (sidekick_window_id[i])
		{
			render_image_free(&sidekick_window[i]);
			sidekick_window_id[i] = 0;
		}
	composed = true;
}

// Weapon ports to capsule cells: the items whose value 30001..31999 gives a front or rear weapon, drawn 2x2 from the power-ups.
static void map_capsules(void)
{
	memset(capsule_cell, 0, sizeof(capsule_cell));
	for (unsigned int i = 0; i <= ENEMY_NUM; ++i)
	{
		const int value = enemyDat[i].value;
		const int port = value > 31000 && value < 32000 ? value - 31000 : value > 30000 && value < 31000 ? value - 30000 : 0;
		if (port > 0 && port <= PORT_NUM && !capsule_cell[port] && enemyDat[i].shapebank == 26 && enemyDat[i].esize == 1)
			capsule_cell[port] = enemyDat[i].egraphic[0];
	}
}

void hud_begin_level(void)
{
	message[0] = '\0';
	level_name_ticks = LEVEL_NAME_TICKS;
	boss_count = 0;
	composed = false;
	flash_ticks = 0;
	charge_blink_ticks = 0;
	last_charge = 0;
	strip_colour = 120;
	strip_change = 1;
	if (!hud_art_ready())
		return;
	map_capsules();
	if (shopSpriteSheet.images == NULL)  // weapons without a capsule show their shop icon
#ifdef __CDROM__
		JE_loadCompShapes(&shopSpriteSheet, '1', 0);
#else
		JE_loadCompShapes(&shopSpriteSheet, '1');
#endif
	view_init();
	compose();
	hud_update();
}

/* --- dynamic elements: the classic update rules in the wide rectangles, driven by dirty checks --- */

static ArmorLevel armor_level(const Player *p)
{
	const int max = MIN((int)p->initial_armor, ARMOR_CAP), armor = (int)p->armor;
	return 4 * armor < max ? ARMOR_LOW : 2 * armor <= max ? ARMOR_MID : ARMOR_HIGH;
}

static bool armor_flashing(unsigned int p)
{
	return player[p].is_alive && armor_level(&player[p]) == ARMOR_LOW;
}

static bool flash_lit(void)
{
	return flash_ticks == 0 || (flash_ticks - 1) / FLASH_TICKS % 2 == 0;
}

// The wide warning shows with the low bar; the classic one (tyrian2.c: sound, repair ship) stays at armour below 6.
static bool warning_for(unsigned int p)
{
	const bool low = armor_flashing(p) && (!isNetworkGame || thisPlayerNum == p + 1);
	return p == 0 ? low : twoPlayerMode && !galagaMode && low;
}

static Uint64 element_state(const HudElement *e)
{
	const Player *p = &player[e->player];
	switch (e->kind)
	{
	case HUD_ART:
		return e->warning >= 0 && warning_for(e->player) && flash_lit();
	case HUD_SIDEKICK:
		return p->items.sidekick[e->slot] | (Uint64)p->sidekick[e->slot].ammo << 16 | (Uint64)p->sidekick[e->slot].ammo_max << 32;
	default:
		break;
	}
	switch (e->value)
	{
	// Two-player and arcade games never draw the classic generator bar.
	case HUD_VALUE_POWER: return twoPlayerMode || onePlayerAction ? 0 : power / 10;
	case HUD_VALUE_SHIELD: return p->shield | (Uint64)p->shield_max << 16;
	case HUD_VALUE_ARMOR: return p->armor | (Uint64)armor_level(p) << 16 | (Uint64)(armor_flashing(e->player) && !flash_lit()) << 24 |
	                             (Uint64)MIN(p->initial_armor, ARMOR_CAP) << 32;
	case HUD_VALUE_WEAPON_POWER: return p->items.weapon[e->slot].power;
	case HUD_VALUE_WEAPON_MODE: return p->weapon_mode;
	case HUD_VALUE_CHARGE: return chargeLevel | (Uint64)(charge_blink_ticks && (charge_blink_ticks - 1) / CHARGE_BLINK_TICKS % 2 == 0) << 8;
	case HUD_VALUE_SIDEKICK_LEVEL: return player[1].items.sidekick_level;
	case HUD_VALUE_SPECIAL: return player[0].items.special;
	case HUD_VALUE_SUPERBOMBS: return p->superbombs;
	// *lives keeps a lost life until the respawn; a ship that blew up already shows the lives it has left.
	case HUD_VALUE_LIVES: return *p->lives - (!p->is_alive && *p->lives > 0);
	case HUD_VALUE_CASH: return p->cash;
	case HUD_VALUE_WEAPON: return p->items.weapon[e->slot].id;
	default: return 0;
	}
}

// The classic bar rule: value + 1 bands of two units from the bottom, base + 2 rising every second band after the first two.
static void draw_bands(const HudElement *e, int value, int base)
{
	int colour = base + 2, wait = 2;
	const int bottom = e->y + e->h, band = 2 * UNIT;
	for (int z = 0; z <= value && (z + 1) * band <= e->h; ++z)
	{
		hud_fill(e->x, bottom - (z + 1) * band, e->w, band, colour);
		if (wait > 0)
			--wait;
		else
		{
			++colour;
			wait = 1;
		}
	}
}

/* The armour bar in one palette-5 index chosen by f = armour / max, never brighter as f falls (L* 44.7 to 7.6): red 119
 * (f >= 3/4) or 118 above a half; amber 247 (f >= 0.42), 22 (f >= 0.30) or 21 from a quarter to a half; below a
 * quarter 114 (f >= 0.12) or 113, alternating with black on the low-armour flash. */
static void draw_armor(const HudElement *e, const Player *p)
{
	const int max = MAX(1, MIN((int)p->initial_armor, ARMOR_CAP)), a = (int)p->armor;
	int colour;
	switch (armor_level(p))
	{
	case ARMOR_HIGH: colour = 4 * a >= 3 * max ? 119 : 118; break;
	case ARMOR_MID: colour = 100 * a >= 42 * max ? 247 : 10 * a >= 3 * max ? 22 : 21; break;
	default: colour = armor_flashing(e->player) && !flash_lit() ? 0 : 100 * a >= 12 * max ? 114 : 113; break;
	}
	const int bottom = e->y + e->h, band = 2 * UNIT;
	for (int z = 0; z <= (int)p->armor && (z + 1) * band <= e->h; ++z)
		hud_fill(e->x, bottom - (z + 1) * band, e->w, band, colour);
}

static const Uint8 *drawn_planes(const RenderImage *image)
{
	return image->hd_pixels ? image->hd_pixels : image->pixels;
}

/* A sidekick's in-game sprite, the first frame with covered pixels: spriteSheet10 2x2 for the companion ships (tr 1 or 2,
 * as JE_mainGamePlayerFunctions draws them), else spriteSheet9 1x1. It is composed into a w x h window, its covered box
 * centred in the left `area` pixels and clipped to them; false when every frame is blank. */
static bool compose_sidekick(RenderImage *out, const JE_OptionType *option, int w, int h, int area)
{
	const bool big = option->tr == 1 || option->tr == 2;
	const Sprite2_array *sheet = big ? &spriteSheet10 : &spriteSheet9;
	const unsigned int cell_count = big ? 4 : 1;
	for (unsigned int f = 0; f < COUNTOF(option->gr); ++f)
	{
		const unsigned int g = option->gr[f];
		if (g == 0)
			continue;
		const unsigned int cells[4] = { g, g + 1, g + 19, g + 20 };
		int x0 = INT_MAX, y0 = INT_MAX, x1 = INT_MIN, y1 = INT_MIN;
		for (unsigned int c = 0; c < cell_count; ++c)
		{
			const RenderImage *cell = sprite2_image(sheet, cells[c]);
			if (!cell)
				continue;
			const Uint8 *coverage = drawn_planes(cell) + (size_t)cell->width * cell->height;
			for (int y = 0; y < cell->height; ++y)
				for (int x = 0; x < cell->width; ++x)
					if (coverage[y * cell->width + x])
					{
						const int cx = (c & 1) * 12 * UNIT + x, cy = (c >> 1) * 14 * UNIT + y;
						x0 = MIN(x0, cx); x1 = MAX(x1, cx + 1);
						y0 = MIN(y0, cy); y1 = MAX(y1, cy + 1);
					}
		}
		if (x0 >= x1)
			continue;
		Uint8 *planes = calloc(2, (size_t)w * h);
		if (!planes)
			abort();
		const int dx = (area - (x1 - x0)) / 2 - x0, dy = (h - (y1 - y0)) / 2 - y0;
		for (unsigned int c = 0; c < cell_count; ++c)
		{
			const RenderImage *cell = sprite2_image(sheet, cells[c]);
			if (!cell)
				continue;
			const Uint8 *pixels = drawn_planes(cell), *coverage = pixels + (size_t)cell->width * cell->height;
			for (int y = 0; y < cell->height; ++y)
				for (int x = 0; x < cell->width; ++x)
				{
					const int tx = (c & 1) * 12 * UNIT + x + dx, ty = (c >> 1) * 14 * UNIT + y + dy;
					if (coverage[y * cell->width + x] && tx >= 0 && tx < area && ty >= 0 && ty < h)
					{
						planes[ty * w + tx] = pixels[y * cell->width + x];
						planes[(size_t)w * h + ty * w + tx] = coverage[y * cell->width + x];
					}
				}
		}
		*out = (RenderImage){ 0 };
		render_image_wrap(out, w, h, planes);
		return true;
	}
	return false;
}

// draw_segmented_gauge's cells (2x2 units, colour 112 + 12 when full, dimmer for the partial one), `per_row` to a row.
static void draw_ammo(int x, int y, unsigned int ammo, unsigned int ammo_max, int per_row, unsigned int cells)
{
	const unsigned int segment = MAX(1, ammo_max / 10), full = ammo / segment;
	for (unsigned int k = 0; k < cells && k <= full; ++k)
	{
		if (k == full && ammo % segment == 0)
			break;
		const Uint8 colour = k < full ? 112 + 12 : 112 + 12 * (ammo % segment) / segment;
		hud_fill(x + (int)(k % per_row) * 3 * UNIT, y + (int)(k / per_row) * 3 * UNIT, 2 * UNIT, 2 * UNIT, colour);
	}
}

// sidekick_window_id: the sidekick and sprite area the window was composed for; NO_SPRITE when every frame is blank.
enum { NO_SPRITE = 1u << 31 };

static void draw_sidekick(size_t index, const HudElement *e, const Player *p, unsigned int id)
{
	const unsigned int ammo = p->sidekick[e->slot].ammo, ammo_max = p->sidekick[e->slot].ammo_max;
	if (id == 0 || id > OPTION_NUM)
	{
		hud_fill(e->x + (e->w - 10 * UNIT) / 2, e->y + (e->h - 2 * UNIT) / 2, 10 * UNIT, 2 * UNIT, LCD_UNLIT);
		return;
	}
	// With ammo the sprite keeps the left 12 units and the gauge takes two rows of five beside it.
	const int area = ammo_max ? 12 * UNIT : e->w;
	const unsigned int key = id | (unsigned int)area << 8;
	if ((sidekick_window_id[index] & ~NO_SPRITE) != key)
	{
		if (sidekick_window_id[index] && !(sidekick_window_id[index] & NO_SPRITE))
			render_image_free(&sidekick_window[index]);
		sidekick_window_id[index] = compose_sidekick(&sidekick_window[index], &options[id], e->w, e->h, area) ? key : key | NO_SPRITE;
	}
	if (!(sidekick_window_id[index] & NO_SPRITE))
	{
		hud_image(e->x, e->y, &sidekick_window[index], RENDER_COPY, 0, 0);
		if (ammo_max)
			draw_ammo(e->x + 13 * UNIT, e->y + (e->h - 5 * UNIT) / 2, ammo, ammo_max, 5, 10);
		return;
	}
	// No visible sprite (MegaMissile): its name icon at the top, the gauge in one row 13 units below.
	const unsigned int icon = options[id].icongr;
	const RenderImage *image = icon > 0 ? sprite_image(OPTION_SHAPES, icon - 1) : NULL;
	if (image)
		hud_image(e->x + (e->w - image->width) / 2, e->y, image, RENDER_COPY, 0, 0);
	draw_ammo(e->x + UNIT, e->y + 13 * UNIT, ammo, ammo_max, 10, (e->w - 3 * UNIT) / (3 * UNIT) + 1);
}

static void draw_element(size_t index, Uint64 state, bool had, Uint64 old)
{
	const HudElement *e = &elements[index];
	const Player *p = &player[e->player];
	switch (e->kind)
	{
	case HUD_ART:
		hud_restore(e->x, e->y, e->w, e->h);
		if (state)
			hud_image(e->x, e->y, &pieces[e->warning], RENDER_COPY, 0, 0);
		break;
	case HUD_BAR:
		if (e->value == HUD_VALUE_POWER)
		{
			// Level L fills L x rows / 90 rows, so 900 power fills the well; rows keep the colour of the level that filled them.
			const int rows = e->h / UNIT, bottom = e->y + e->h;
			const int level = MIN((int)state, POWER_LEVELS), previous = had ? MIN((int)old, POWER_LEVELS) : 0;
			const int filled = level * rows / POWER_LEVELS, before = previous * rows / POWER_LEVELS;
			if (filled > before)
				hud_fill(e->x, bottom - filled * UNIT, e->w, (filled - before) * UNIT, e->colour + level / 7);
			else
				hud_restore(e->x, bottom - before * UNIT, e->w, (before - filled) * UNIT);
			break;
		}
		hud_restore(e->x, e->y, e->w, e->h);
		if (e->value == HUD_VALUE_SHIELD)
			draw_bands(e, p->shield, e->colour);
		else
			draw_armor(e, p);
		if (e->value == HUD_VALUE_SHIELD && p->shield != p->shield_max && p->shield_max * 2 * UNIT + UNIT <= e->h)
			hud_fill(e->x, e->y + e->h - UNIT - p->shield_max * 2 * UNIT, e->w, 1, 68);
		break;
	case HUD_SEGMENTS:
		hud_restore(e->x, e->y, e->w, e->h);
		for (unsigned int j = 1; j <= state && (int)(j * (e->cell_w + e->gap)) <= e->w + e->gap; ++j)
			hud_fill(e->x + (j - 1) * (e->cell_w + e->gap), e->y, e->cell_w, e->cell_h, e->colour + j);
		break;
	case HUD_PIPS:
	{
		hud_restore(e->x, e->y, e->w, e->h);
		// The charge lights a pip a level, none while it blinks; the sidekick level, 101 to 103, lights one to three.
		const int lit = e->value == HUD_VALUE_CHARGE ? (state >> 8 ? 0 : (int)(state & 0xff)) : (int)state - 100;
		for (unsigned int k = 0; k < e->count; ++k)
			hud_fill(e->x + k * (e->cell_w + e->gap), e->y, e->cell_w, e->cell_h, (int)k < lit ? e->colour_on : e->colour_off);
		break;
	}
	case HUD_LAMPS:
	{
		hud_restore(e->x, e->y, e->w, e->h);
		const RenderImage *lit = sprite_image(OPTION_SHAPES, 18), *unlit = sprite_image(OPTION_SHAPES, 19);
		if (lit && unlit)
		{
			hud_image(e->x, e->y, state == 1 ? lit : unlit, RENDER_COPY, 0, 0);
			hud_image(e->x + e->w - 10 * UNIT, e->y, state == 1 ? unlit : lit, RENDER_COPY, 0, 0);
		}
		break;
	}
	case HUD_SIDEKICK:
		hud_restore(e->x, e->y, e->w, e->h);
		draw_sidekick(index, e, p, state & 0xffff);
		break;
	case HUD_ICON:
		hud_restore(e->x, e->y, e->w, e->h);
		if (state > 0)
			hud_sprite2x2(e->x, e->y, &spriteSheet10, special[state].itemgraphic);
		else
			hud_image(e->x, e->y, &pieces[special_empty_piece], RENDER_COPY, 0, 0);
		break;
	case HUD_WEAPON:
		hud_restore(e->x, e->y, e->w, e->h);
		if (state == 0 || state > PORT_NUM)
		{
			if (state == 0 && e->slot == REAR_WEAPON)
				hud_image(e->x, e->y, &pieces[rear_empty_piece], RENDER_COPY, 0, 0);
		}
		else if (capsule_cell[state])
			hud_sprite2x2(e->x, e->y, &spriteSheet10, capsule_cell[state]);
		else if (weaponPort[state].itemgraphic)
			hud_sprite2x2(e->x, e->y, &shopSpriteSheet, weaponPort[state].itemgraphic);
		break;
	case HUD_LEDS:
		hud_restore(e->x, e->y, e->w, e->h);
		hud_image(e->x, e->y, &pieces[state == 1 ? lamp_lit_piece : lamp_unlit_piece], RENDER_COPY, 0, 0);
		hud_image(e->x, e->y + 3 * UNIT, &pieces[state == 2 ? lamp_lit_piece : lamp_unlit_piece], RENDER_COPY, 0, 0);
		break;
	case HUD_ICONS:
	{
		hud_restore(e->x, e->y, e->w, e->h);
		const int count = (int)state - e->minus;
		const RenderImage *icon = sprite2_image(&spriteSheet9, e->sprite);
		if (!icon)
			break;
		if (count > 0 && count < e->count_from)
		{
			for (int k = 0; k < count; ++k)
				hud_image(e->x + (k % e->per_row) * (e->cell_w + 2 * UNIT), e->y + (k / e->per_row) * e->cell_h, icon, RENDER_COPY, 0, 0);
			break;
		}
		// The icon, grey at zero, then xN; a long count moves left to end inside the plate.
		char text[16];
		snprintf(text, sizeof(text), "x%d", MAX(count, 0));
		hud_image(e->x, e->y, icon, count > 0 ? RENDER_COPY : RENDER_HV, 0, count > 0 ? 0 : EMPTY_GREY);
		hud_text(MIN(e->x + e->cell_w + 3 * UNIT, e->x + e->w - UNIT - hud_text_width(text)), e->y + 4 * UNIT, text, 2, 6, true);
		break;
	}
	case HUD_NUMBER:
	{
		hud_restore(e->x, e->y, e->w, e->h);
		char digits[24];
		snprintf(digits, sizeof(digits), "%llu", (unsigned long long)state);
		const char *shown = digits + MAX(0, (int)strlen(digits) - e->count);
		const int length = strlen(shown), glyph = 3 * UNIT;
		const int left = e->x + e->w - (length * e->advance - (e->advance - glyph));
		// Four black copies a pixel away, then hue 2 brightness +4: JE_textShade(FULL_SHADE) at density 2.
		static const int offsets[][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
		for (unsigned int pass = 0; pass <= COUNTOF(offsets); ++pass)
			for (int k = 0; k < length; ++k)
			{
				const RenderImage *digit = &pieces[digit_piece + (shown[k] - '0')];
				if (pass < COUNTOF(offsets))
					hud_image(left + k * e->advance + offsets[pass][0], e->y + offsets[pass][1], digit, RENDER_BLACK, 0, 0);
				else
					hud_image(left + k * e->advance, e->y, digit, RENDER_HV_UNSAFE, 2 << 4, 4);
			}
		break;
	}
	}
}

void hud_update(void)
{
	if (!art_loaded || !composed)
		return;
	if (level_name_ticks)
		--level_name_ticks;
	if (two_player_layout != (twoPlayerMode && !galagaMode) || arcade_lives != onePlayerAction)
		compose();
	flash_ticks = armor_flashing(0) || (two_player_layout && armor_flashing(1)) ? flash_ticks + 1 : 0;
	if (charge_blink_ticks)
		--charge_blink_ticks;
	if (chargeLevel == chargeMax && last_charge < chargeMax)
		charge_blink_ticks = CHARGE_BLINK_TICKS * CHARGE_BLINKS;
	last_charge = chargeLevel;
	if (warning_for(0) || warning_for(1))
	{
		const int top = 113 + 14 - (int)(warning_for(0) ? player[0].armor : player[1].armor) * 2;
		strip_colour += strip_change;
		if (strip_colour > top)
		{
			strip_change = -strip_change;
			strip_colour = top;
		}
		else if (strip_colour < 113)
			strip_change = -strip_change;
	}
	for (size_t i = 0; i < element_count; ++i)
	{
		const HudElement *e = &elements[i];
		if ((e->kind == HUD_ART && e->warning < 0) || !shown(e))
			continue;
		const Uint64 state = element_state(e);
		if (cached[i] && cache[i] == state)
			continue;
		draw_element(i, state, cached[i], cache[i]);
		cache[i] = state;
		cached[i] = true;
	}
}

/* --- overlays over the wide playfield --- */

void hud_message(const char *text)
{
	snprintf(message, sizeof(message), "%s", text);
}

void hud_boss_bars(unsigned int bars, const unsigned int *armor, const unsigned int *flash)
{
	boss_count = MIN(bars, 2u);
	for (unsigned int b = 0; b < boss_count; ++b)
	{
		boss_armor[b] = armor[b];
		boss_flash[b] = flash[b];
	}
}

static void bar_x(int x1, int y1, int x2, int y2, Uint8 colour)
{
	fill_rectangle_xy(wide_display, x1, y1, x2, y1, colour + 1);
	fill_rectangle_xy(wide_display, x1, y1 + 1, x2, y2 - 1, colour);
	fill_rectangle_xy(wide_display, x1, y2, x2, y2, colour - 1);
}

static void draw_strip(const HudOverlays *o)
{
	hud_image(o->strip_cap_left.x, o->strip_cap_left.y, &pieces[cap_left_piece], RENDER_COPY, 0, 0);
	const RenderImage *strip = sprite_image(OPTION_SHAPES, 36);
	if (strip)
		hud_image(o->message_strip.x, o->message_strip.y, strip, RENDER_COPY, 0, 0);
	hud_image(o->strip_cap_right.x, o->strip_cap_right.y, &pieces[cap_right_piece], RENDER_COPY, 0, 0);
}

void hud_draw_overlays(void)
{
	if (!art_loaded || !composed || !view_in_gameplay())
		return;
#ifdef OPENTYRIAN_DEV_HARNESS
	if (dev_harness_hide_hud())
		return;
#endif
	const HudOverlays *o = overlays;
	const SDL_Rect field = VIEW_WIDE_VIEWPORT;

	if (warning_for(0) || warning_for(1))
	{
		fill_rectangle_xy(wide_display, field.x, field.y, field.x + field.w - 1, field.y + 2, strip_colour);
		fill_rectangle_xy(wide_display, field.x, field.y + field.h - 2, field.x + field.w - 1, field.y + field.h - 1, strip_colour);
		JE_outText(wide_display, o->warning_text.x / UNIT, o->warning_text.y / UNIT, "WARNING", 7, (strip_colour % 16) / 2);
	}

	const bool show_name = level_name_ticks > 0;
	if (textErase > 0 || show_name)
		draw_strip(o);
	if (textErase > 0)
		JE_outText(wide_display, o->message_text.x / UNIT, o->message_text.y / UNIT, message, 0, 4);
	if (show_name)
		JE_outText(wide_display, (o->level_name.x + o->level_name.w) / UNIT - JE_textWidth(levelName, TINY_FONT), o->level_name.y / UNIT, levelName, 12, 4);

	const int cx = (o->boss_bar.x + o->boss_bar.w / 2) / UNIT, by = o->boss_bar.y / UNIT, bh = o->boss_bar.h / UNIT;
	for (unsigned int b = 0; b < boss_count; ++b)
	{
		const int x = boss_count == 2 ? cx + (b == 0 ? -35 : 35) : cx;
		bar_x(x - 25, by, x + 25, by + bh - 1, 115);
		bar_x(x - boss_armor[b] / 10, by, x + (boss_armor[b] + 5) / 10, by + bh - 1, 118 + boss_flash[b]);
	}

	if (levelTimer && levelTimerCountdown > 0)
	{
		char buffer[32];
		snprintf(buffer, sizeof(buffer), "%d.%d", levelTimerCountdown / 100, (levelTimerCountdown / 10) % 10);
		JE_dString(wide_display, o->level_timer.x / UNIT, o->level_timer.y / UNIT, buffer, SMALL_FONT_SHAPES);
		JE_textShade(wide_display, o->level_timer.x / UNIT + 44, o->level_timer.y / UNIT + 4, miscText[66], 7, (levelTimerCountdown % 20) / 3, FULL_SHADE);
	}

	if (play_demo)
		JE_dString(wide_display, (o->insert_coin.x + o->insert_coin.w / 2) / UNIT - JE_textWidth(miscText[7], SMALL_FONT_SHAPES) / 2, o->insert_coin.y / UNIT, miscText[7], SMALL_FONT_SHAPES);

	// Texts with no HUD slot stay where the classic view draws them on the playfield.
	const int x0 = field.x - VIEW_WIDE_CAMERA.x, y0 = field.y - VIEW_WIDE_CAMERA.y;
	if (isNetworkGame && two_player_layout)
		for (unsigned int p = 0; p < 2; ++p)
		{
			const char *name = JE_getName(p + 1);
			JE_textShade(wide_display, x0 + (p == 0 ? 28 : 285 - JE_textWidth(name, TINY_FONT)), y0 + 8, name, 2, 6, FULL_SHADE);
		}
	if (youAreCheating)
		JE_outText(wide_display, x0 + 90, y0 + 170, "Cheaters always prosper.", 3, 4);
}

void hud_modal_message(const char *text)
{
	if (!art_loaded || !composed)
		return;
#ifdef OPENTYRIAN_DEV_HARNESS
	// Like the gameplay message strip, it overlaps the classic crop's bottom rows, which crop gates compare without HUD.
	if (dev_harness_hide_hud())
		return;
#endif
	RenderTarget *target = render_target_ref(wide_display);
	const SDL_Point origin = target->origin;
	target->origin = (SDL_Point){ 0, 0 };
	draw_strip(overlays);
	const HudRect t = overlays->message_text;
	JE_outText(wide_display, (t.x + t.w / 2) / UNIT - JE_textWidth(text, TINY_FONT) / 2, t.y / UNIT, text, 0, 4);
	target->origin = origin;
}

#ifdef OPENTYRIAN_DEV_HARNESS
static unsigned int banner_depth;
static Uint32 banner_stack;
#endif

void hud_banner_begin(void)
{
#ifdef OPENTYRIAN_DEV_HARNESS
	const bool hide = dev_harness_hide_hud();
	assert(banner_depth < 32);
	banner_stack = banner_stack << 1 | hide;
	++banner_depth;
	if (hide)
		++render_world_muted;
#endif
}

void hud_banner_end(void)
{
#ifdef OPENTYRIAN_DEV_HARNESS
	assert(banner_depth > 0);
	if (banner_stack & 1)
		--render_world_muted;
	banner_stack >>= 1;
	--banner_depth;
#endif
}

#ifdef OPENTYRIAN_DEV_HARNESS
void hud_art_each(void (*visit)(unsigned int block, unsigned int slot, const RenderImage *image))
{
	if (hud_art_ready())
		for (unsigned int i = 0; i < HUD_PIECE_COUNT; ++i)
			visit(hud_pieces[i].block, hud_pieces[i].slot, &pieces[i]);
}
#endif
