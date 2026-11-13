#include "wide_polish.h"

#include <assert.h>

#include "display_list.h"
#include "episodes.h"
#include "hd_assets.h"
#include "palette.h"
#include "view.h"

#include <stdlib.h>
#include <string.h>

bool haze_setting = true;

Uint8 haze_index(Uint8 index)
{
	return (index & 0xf0) | ((index & 15) > 2 ? (index & 15) - 2 : 0);
}

bool haze_active(const RenderTarget *target)
{
	bool on = haze_setting;
#ifdef OPENTYRIAN_DEV_HARNESS
	const char *forced = getenv("OPENTYRIAN_HAZE");
	if (forced)
		on = atoi(forced) != 0;
#endif
	return on && wide_display && target->surface == wide_display;
}

void haze_span(RenderTarget target, int y, int x, int w)
{
	if (w <= 0)
		return;
	for (int subrow = 0; subrow < target.scale; ++subrow)
	{
		Uint8 *p = render_row(target, y - target.origin.y, subrow) + (x - target.origin.x) * target.scale;
		for (int i = 0; i < w * target.scale; ++i)
			p[i] = haze_index(p[i]);
	}
}

typedef struct
{
	Sint16 x, y, vx, vy;
	Sprite2_array *sheet;
	Uint16 index;
	Uint8 age;
	bool used;
} ShotTail;

enum { TAIL_COUNT = 64, TAIL_TICKS = 90 };
static ShotTail tails[TAIL_COUNT];
static unsigned int next_tail;

void shot_tail_add(int x, int y, int vx, int vy, Sprite2_array *sheet, unsigned int index)
{
	if (index == 0 || index > sheet->count || (vx == 0 && vy == 0))
		return;
	// A shot culled where its 12x14 sprite overlaps the classic crop vanishes there, as in classic.
	const SDL_Rect crop = RENDER_CLASSIC_VIEW;
	if (x + 12 > crop.x && x < crop.x + crop.w && y + 14 > crop.y && y < crop.y + crop.h)
		return;
	tails[next_tail] = (ShotTail){ x, y, vx, vy, sheet, index, 0, true };
	next_tail = (next_tail + 1) % TAIL_COUNT;
}

void shot_tails_tick(SDL_Surface *surface)
{
	// The wide camera in world units; a 12x14 sprite at (x, y) leaves it on any side.
	const SDL_Rect camera = VIEW_WIDE_CAMERA;
	for (unsigned int i = 0; i < TAIL_COUNT; ++i)
	{
		ShotTail *t = &tails[i];
		if (!t->used)
			continue;
		if (t->age)
		{
			t->x += t->vx;
			t->y += t->vy;
		}
		if (++t->age > TAIL_TICKS || t->x + 12 <= camera.x || t->x >= camera.x + camera.w ||
		    t->y + 14 <= camera.y || t->y >= camera.y + camera.h)
		{
			t->used = false;
			continue;
		}
		// Hidden commands only replay on camera targets, outside the classic crop.
		if (!display_list_recording())
			continue;
		display_list_classic_visible(false);
		blit_sprite2(surface, t->x, t->y, *t->sheet, t->index);
		display_list_classic_visible(true);
	}
}

void shot_tails_clear(void)
{
	memset(tails, 0, sizeof(tails));
	next_tail = 0;
}

/* --- pickup glows: drawn before the sprite, display only --- */

#include "glow_tables.h"

typedef enum { GLOW_NONE, GLOW_RED, GLOW_GOLD, GLOW_ORANGE, GLOW_BLUE, GLOW_PURPLE, GLOW_CATEGORIES } GlowCategory;

// Rim ramps (dim to bright), dark edge for bright ground and light inner rim for lava; orange uses the under-glow.
static const Uint8 rim_ramp[GLOW_CATEGORIES][8] = {
	[GLOW_RED] = { 114, 115, 116, 117, 118, 119, 73, 74 },
	[GLOW_GOLD] = { 20, 22, 248, 250, 123, 124, 125 },
	[GLOW_BLUE] = { 146, 148, 150, 152, 154, 156, 158 },
	[GLOW_PURPLE] = { 84, 86, 88, 90, 91, 92, 93 },
};
static const Uint8 rim_length[GLOW_CATEGORIES] = { [GLOW_RED] = 8, [GLOW_GOLD] = 7, [GLOW_BLUE] = 7, [GLOW_PURPLE] = 7 };
static const Uint8 rim_edge[GLOW_CATEGORIES] = { [GLOW_RED] = 113, [GLOW_GOLD] = 18, [GLOW_BLUE] = 145, [GLOW_PURPLE] = 81 };
static const Uint8 rim_light[GLOW_CATEGORIES] = { [GLOW_RED] = 77, [GLOW_GOLD] = 127, [GLOW_BLUE] = 159, [GLOW_PURPLE] = 94 };
static const Uint8 under_ramp[6] = { 247, 248, 120, 121, 122, 123 };

static Uint8 glow_category[ENEMY_NUM + 1];
// 1000 x palette-5 luma (0.299R + 0.587G + 0.114B on 8-bit components), exact in integers.
static Uint32 luma1000[256];
static unsigned int glow_clock;

static bool static_graphics(const __typeof__(enemyDat[0]) *data)
{
	if (data->animate != 1 || data->ani <= 1)
		return true;
	unsigned int first = 0;
	for (unsigned int i = 0; i < data->ani && i < COUNTOF(data->egraphic); ++i)
	{
		const unsigned int g = data->egraphic[i];
		if (g == 0 || g == 999)
			continue;
		if (first && g != first)
			return false;
		first = g;
	}
	return true;
}

void pickup_glows_classify(void)
{
	for (unsigned int i = 0; i < 256; ++i)
		luma1000[i] = 299u * palettes[5][i].r + 587u * palettes[5][i].g + 114u * palettes[5][i].b;
	for (unsigned int i = 0; i <= ENEMY_NUM; ++i)
	{
		const int value = enemyDat[i].value;
		GlowCategory category = GLOW_NONE;
		if (value > 20000 && value < 30000)
			category = GLOW_RED;
		else if (value == -4 || value == -5)
			category = GLOW_ORANGE;
		else if (value == 30000 || value > 32100)
			category = GLOW_PURPLE;
		else if (value > 30000)
			category = GLOW_BLUE;
		else if (value >= 2 && value <= 9999)
			category = GLOW_GOLD;
		glow_category[i] = static_graphics(&enemyDat[i]) ? category : GLOW_NONE;
	}
	glow_clock = 0;
}

void pickup_glows_tick(void)
{
	++glow_clock;
}

enum { RIM_REACH = 5, UNDER_PAD = 12, CELL_W = 24, CELL_H = 28, GLOW_CACHE = 32 };
enum { RIM_W = 2 * CELL_W + 2 * RIM_REACH, RIM_H = 2 * CELL_H + 2 * RIM_REACH, UNDER_W = 2 * CELL_W + 2 * UNDER_PAD, UNDER_H = 2 * CELL_H + 2 * UNDER_PAD };

/* A sprite's glow field, built once on the main thread from its assembled 1- or 4-cell HD coverage and immutable
 * afterwards, so replays only look it up. Rim: squared distance (HD px) to the silhouette, 0 on it or beyond reach.
 * Under-glow: (1 - r)^0.6 in Q16, 0 on the silhouette or outside the ellipse. Commands hold a reference. */
struct GlowMask
{
	const RenderImage *image;
	Uint64 generation;
	bool large, hd;
	Uint8 category, width, height;
	unsigned int references;
	Uint32 last_use;
	Uint8 distance[RIM_H][RIM_W];
	Uint16 under[UNDER_H][UNDER_W];
};

static GlowMask *glow_cache[GLOW_CACHE];
static Uint32 glow_uses;

static bool silhouette(const Sprite2_array *sheet, unsigned int index, bool large, bool hd, Uint64 rows[2 * CELL_H])
{
	static const int cells[4][3] = { { 0, 0, 0 }, { CELL_W, 0, 1 }, { 0, CELL_H, 19 }, { CELL_W, CELL_H, 20 } };
	bool any = false;
	memset(rows, 0, sizeof(rows[0]) * 2 * CELL_H);
	for (unsigned int k = 0; k < (large ? 4u : 1u); ++k)
	{
		const unsigned int cell = index + cells[k][2];
		if (cell == 0 || cell > sheet->count)
			continue;
		const RenderImage *image = &sheet->images[cell - 1];
		const Uint8 *plane = hd && image->hd_pixels ? image->hd_pixels : image->pixels;
		const Uint8 *coverage = plane + image->width * image->height;
		for (int r = 0; r < image->height && r < CELL_H; ++r)
			for (int c = 0; c < image->width && c < CELL_W; ++c)
				if (coverage[r * image->width + c])
				{
					rows[cells[k][1] + r] |= (Uint64)1 << (cells[k][0] + c);
					any = true;
				}
	}
	return any;
}

static inline bool covered(const Uint64 *rows, int width, int height, int c, int r)
{
	return r >= 0 && r < height && c >= 0 && c < width && (rows[r] >> c & 1);
}

static void build_rim(GlowMask *mask, const Uint64 *rows)
{
	enum { INF = 255 };
	const int w = mask->width, h = mask->height, gw = w + 2 * RIM_REACH, gh = h + 2 * RIM_REACH;
	Uint8 vertical[RIM_H][RIM_W];
	for (int gy = 0; gy < gh; ++gy)
		for (int gx = 0; gx < gw; ++gx)
		{
			Uint8 best = INF;
			for (int dr = -RIM_REACH; dr <= RIM_REACH; ++dr)
				if (dr * dr < best && covered(rows, w, h, gx - RIM_REACH, gy - RIM_REACH + dr))
					best = dr * dr;
			vertical[gy][gx] = best;
		}
	for (int gy = 0; gy < gh; ++gy)
		for (int gx = 0; gx < gw; ++gx)
		{
			int d2 = INF;
			if (!covered(rows, w, h, gx - RIM_REACH, gy - RIM_REACH))
				for (int dc = -RIM_REACH; dc <= RIM_REACH; ++dc)
					if (gx + dc >= 0 && gx + dc < gw && vertical[gy][gx + dc] != INF)
						d2 = MIN(d2, dc * dc + vertical[gy][gx + dc]);
			mask->distance[gy][gx] = d2 < 36 ? d2 : 0;
		}
}

// underglow-spec.md: r^2 = ((gx - cx) / rx)^2 + ((gy - cy) / 9)^2 with cx = (xmin + xmax) / 2, cy = ybottom + 1 and
// rx = max(14, 0.62 (xmax - xmin)), as the exact fraction num / den of the doubled x offset ux = 2 (gx - cx).
static void build_under(GlowMask *mask, const Uint64 *rows)
{
	const int w0 = mask->width, h0 = mask->height;
	int xmin = w0, xmax = -1, ybottom = -1;
	for (int r = 0; r < h0; ++r)
		for (int c = 0; c < w0; ++c)
			if (covered(rows, w0, h0, c, r))
			{
				xmin = MIN(xmin, c);
				xmax = MAX(xmax, c);
				ybottom = r;
			}
	const Sint64 w = xmax - xmin;
	const bool wide = 62 * w > 1400;
	const Sint64 den = wide ? 3844 * w * w * 81 : 784 * 81;
	for (int gy = 0; gy < h0 + 2 * UNDER_PAD; ++gy)
		for (int gx = 0; gx < w0 + 2 * UNDER_PAD; ++gx)
		{
			const int c = gx - UNDER_PAD, r = gy - UNDER_PAD;
			mask->under[gy][gx] = 0;
			if (xmax < 0 || covered(rows, w0, h0, c, r))
				continue;
			const Sint64 ux = 2 * c - (xmin + xmax), uy = r - (ybottom + 1);
			const Sint64 num = wide ? 2500 * 81 * ux * ux + 3844 * w * w * uy * uy : 81 * ux * ux + 784 * uy * uy;
			const Sint64 index = 4096 * num / den;
			if (index < 4096)
				mask->under[gy][gx] = under_base[index];
		}
}

// The cached field of a sprite, built when first drawn; NULL when every slot is still referenced.
static GlowMask *glow_field(const Sprite2_array *sheet, unsigned int index, bool large, bool hd, GlowCategory category)
{
	const RenderImage *image = &sheet->images[index - 1];
	GlowMask **empty = NULL, **oldest = NULL;
	for (unsigned int i = 0; i < GLOW_CACHE; ++i)
	{
		GlowMask *entry = glow_cache[i];
		if (!entry)
		{
			if (!empty)
				empty = &glow_cache[i];
		}
		else if (entry->image == image && entry->generation == image->generation && entry->large == large &&
		         entry->hd == hd && entry->category == category)
		{
			entry->last_use = ++glow_uses;
			return entry;
		}
		else if (entry->references == 0 && (!oldest || (*oldest)->last_use > entry->last_use))
			oldest = &glow_cache[i];
	}
	GlowMask **slot = empty ? empty : oldest;
	if (!slot || (!*slot && !(*slot = malloc(sizeof(GlowMask)))))
		return NULL;
	GlowMask *mask = *slot;
	Uint64 rows[2 * CELL_H];
	memset(mask, 0, sizeof(*mask));
	mask->image = image;
	mask->generation = image->generation;
	mask->large = large;
	mask->hd = hd;
	mask->category = category;
	mask->width = large ? 2 * CELL_W : CELL_W;
	mask->height = large ? 2 * CELL_H : CELL_H;
	mask->last_use = ++glow_uses;
	if (!silhouette(sheet, index, large, hd, rows))
		mask->width = 0;  // nothing to glow around
	else if (category == GLOW_ORANGE)
		build_under(mask, rows);
	else
		build_rim(mask, rows);
	return mask;
}

void pickup_glow_release(GlowMask *mask)
{
	assert(mask->references > 0);
	--mask->references;
}

static inline bool reddish(Uint8 index)
{
	return (index >= 64 && index <= 79) || (index >= 112 && index <= 127) || (index >= 240 && index <= 253);
}

// The destination pixel at physical (tx, ty) of the target, or NULL off it or hidden there.
static inline Uint8 *glow_pixel(RenderTarget target, int tx, int ty)
{
	if (tx < 0 || ty < 0 || tx >= target.width * 2 || ty >= target.height * 2 ||
	    !render_point_visible(target, target.origin.x + tx / 2, target.origin.y + ty / 2))
		return NULL;
	return target.pixels + ty * target.physical_pitch + tx;
}

// rim-spec.md steps 2-6, from the cached squared distances.
static void draw_rim(RenderTarget target, int bx, int by, const GlowMask *mask, GlowCategory category, unsigned int phase)
{
	const int gw = mask->width + 2 * RIM_REACH, gh = mask->height + 2 * RIM_REACH;
	const Uint8 *ramp = rim_ramp[category];
	const int n1 = rim_length[category] - 1;
	for (int gy = 0; gy < gh; ++gy)
		for (int gx = 0; gx < gw; ++gx)
		{
			const int d2 = mask->distance[gy][gx];
			if (d2 == 0)
				continue;
			const Sint64 q = rim_q[phase][d2];
			if (q * 50 <= 65536)  // q <= 0.02
				continue;
			const int tx = bx - RIM_REACH + gx, ty = by - RIM_REACH + gy;
			Uint8 *pixel = glow_pixel(target, tx, ty);
			if (!pixel)
				continue;
			const Uint8 ground = *pixel;
			// level = round((n - 1) * (0.9 q + 0.02 (ground & 15))), q in Q16
			const Sint64 scaled = (Sint64)n1 * (90 * q + 131072 * (ground & 15));
			Uint8 out = ramp[MIN(n1, (int)((2 * scaled + 6553600) / 13107200))];
			bool write;
			if (luma1000[ground] >= 140000)
			{
				write = true;
				if (q * 100 < 14 * 65536)
					out = rim_edge[category];
			}
			else
				write = q * 100 < 15 * 65536 ? ((tx + 2 * ty) & 3) == 0 : q * 100 < 35 * 65536 ? ((tx + ty) & 1) == 0 : true;
			if (reddish(ground) && d2 <= 4)
			{
				out = rim_light[category];
				write = true;
			}
			if (write)
				*pixel = out;
		}
}

// underglow-spec.md, from the cached ellipse strengths.
static void draw_under(RenderTarget target, int bx, int by, const GlowMask *mask, unsigned int phase)
{
	const int gw = mask->width + 2 * UNDER_PAD, gh = mask->height + 2 * UNDER_PAD;
	for (int gy = 0; gy < gh; ++gy)
		for (int gx = 0; gx < gw; ++gx)
		{
			const Uint16 base = mask->under[gy][gx];
			if (base == 0)
				continue;
			const Sint64 q = (Sint64)base * under_pulse[phase] >> 16;
			if (q * 50 <= 65536)  // q <= 0.02
				continue;
			const int tx = bx - UNDER_PAD + gx, ty = by - UNDER_PAD + gy;
			Uint8 *pixel = glow_pixel(target, tx, ty);
			if (!pixel)
				continue;
			const Uint8 ground = *pixel;
			// level = round(5 (0.85 q + 0.35 (ground & 15) / 15))
			const Sint64 scaled = 5 * (255 * q + 458752 * (ground & 15));
			const Uint8 out = under_ramp[MIN(5, (int)((2 * scaled + 19660800) / 39321600))];
			const bool pass = q * 100 < 18 * 65536 ? ((tx + 2 * ty) & 3) == 0 : q * 10 < 4 * 65536 ? ((tx + ty) & 1) == 0 : true;
			if (pass && (q * 2 >= 65536 || luma1000[out] > luma1000[ground] + 4000))
				*pixel = out;
		}
}

static void draw_glow(RenderTarget target, int x, int y, const GlowMask *mask, GlowCategory category, unsigned int phase)
{
	if (target.scale != 2 || mask->width == 0)
		return;
	const int bx = (x - target.origin.x) * 2, by = (y - target.origin.y) * 2;
	if (category == GLOW_ORANGE)
		draw_under(target, bx, by, mask, phase);
	else if (category != GLOW_NONE && category < GLOW_CATEGORIES)
		draw_rim(target, bx, by, mask, category, phase);
}

static void replay_glow(const RenderCommand *command, RenderTarget *target, RenderTarget *source)
{
	(void)source;
	draw_glow(*target, command->glow.x, command->glow.y, command->glow.mask, command->glow.category, command->glow.phase);
}

void pickup_glow_draw(SDL_Surface *surface, int x, int y, unsigned int enemy_type, bool large, const Sprite2_array *sheet,
                      unsigned int index)
{
	if (enemy_type > ENEMY_NUM || glow_category[enemy_type] == GLOW_NONE || index == 0 || index > sheet->count ||
	    render_world_target_muted(surface))
		return;
	const RenderTarget target = render_target(surface);
	if (target.scale != 2)
		return;
	const GlowCategory category = glow_category[enemy_type];
	const RenderImage *image = &sheet->images[index - 1];
	GlowMask *mask = glow_field(sheet, index, large, image->hd_pixels && (image->content_override || hd_art_enabled), category);
	if (!mask || mask->width == 0)
		return;
	const unsigned int phase = glow_clock % GLOW_PERIOD;
	const int bx = large ? x - 6 : x, by = large ? y - 7 : y, pad = category == GLOW_ORANGE ? UNDER_PAD : RIM_REACH;
	const int margin = (pad + 1) / 2;
	RenderCommand *command = display_list_record(RENDER_OP_GLOW, replay_glow, surface, NULL, NULL, 0, false,
		render_span_box(surface, bx - margin, by - margin, mask->width / 2 + 2 * margin, mask->height / 2 + 2 * margin, true));
	if (command)
	{
		command->glow.x = bx;
		command->glow.y = by;
		command->glow.category = category;
		command->glow.phase = phase;
		command->glow.mask = mask;
		++mask->references;
		return;
	}
	draw_glow(target, bx, by, mask, category, phase);
}
