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

/* Light colours: a capsule glows in its own art's background hue; a special capsule, whose art has no backplate of its
 * own colour, glows through the capsule hues in turn; armour repair gets a round dusky red halo, static cash a gold
 * glow, superbombs and the HOT DOG the orange under-glow. */
typedef enum { GLOW_NONE, GLOW_RED, GLOW_GOLD, GLOW_ORANGE, GLOW_CAPSULE, GLOW_SPECIAL, GLOW_CATEGORIES } GlowCategory;

/* A light ramp: for each target luma, the dimmest step at least that bright and the brightest step at most that
 * bright (0 if none); its brightest step; a light inner edge for lava. Ramps 0-15 are palette-5 hue rows. */
enum { LIFT = 170, PICK = 256 + LIFT, HUES = 16, RAMP_RED = HUES, RAMP_GOLD, RAMPS, CAPSULE_FALLBACK = 9 };
typedef struct { Uint8 pick[PICK], below[256]; Uint8 brightest, light; } GlowRamp;
static GlowRamp ramps[RAMPS];
// Red: the dusky row 4 without its pale steps; gold.
static const Uint8 fixed_steps[2][9] = {
	{ 65, 66, 67, 68, 69, 70, 71, 72, 73 },
	{ 20, 22, 248, 250, 123, 124, 125 },
};
static const Uint8 fixed_count[2] = { 9, 7 }, fixed_light[2] = { 75, 127 };
// The special capsules' glow steps through the front, sidekick, cash and rear capsule colours, 7 frames each.
static const Uint8 prism_ramps[4] = { 13, 2, RAMP_GOLD, 4 };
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

static void build_ramp(GlowRamp *ramp, const Uint8 *steps, unsigned int count, Uint8 light)
{
	Uint8 sorted[16];
	for (unsigned int i = 0; i < count; ++i)  // insertion sort by luma, stable
	{
		unsigned int j = i;
		for (; j > 0 && luma1000[sorted[j - 1]] > luma1000[steps[i]]; --j)
			sorted[j] = sorted[j - 1];
		sorted[j] = steps[i];
	}
	unsigned int k = 0;
	for (unsigned int lt = 0; lt < PICK; ++lt)
	{
		while (k < count && luma1000[sorted[k]] < lt * 1000u)
			++k;
		ramp->pick[lt] = k < count ? sorted[k] : 0;
	}
	for (unsigned int lt = 0, j = 0; lt < 256; ++lt)
	{
		while (j < count && luma1000[sorted[j]] <= lt * 1000u)
			++j;
		ramp->below[lt] = j > 0 ? sorted[j - 1] : 0;
	}
	ramp->brightest = sorted[count - 1];
	ramp->light = light ? light : ramp->brightest;
}

void pickup_glows_classify(void)
{
	for (unsigned int i = 0; i < 256; ++i)
		luma1000[i] = 299u * palettes[5][i].r + 587u * palettes[5][i].g + 114u * palettes[5][i].b;
	for (unsigned int h = 0; h < HUES; ++h)
	{
		Uint8 steps[16];
		for (unsigned int v = 0; v < 16; ++v)
			steps[v] = h * 16 + v;
		build_ramp(&ramps[h], steps, 16, 0);
	}
	for (unsigned int f = 0; f < 2; ++f)
		build_ramp(&ramps[RAMP_RED + f], fixed_steps[f], fixed_count[f], fixed_light[f]);
	for (unsigned int i = 0; i <= ENEMY_NUM; ++i)
	{
		const int value = enemyDat[i].value;
		GlowCategory category = GLOW_NONE;
		if (value > 20000 && value < 30000)
			category = GLOW_RED;
		else if (value == -4 || value == -5)
			category = GLOW_ORANGE;
		else if (value > 32100)
			category = GLOW_SPECIAL;
		else if (value >= 30000)
			category = GLOW_CAPSULE;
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

enum { PAD = GLOW_REACH, CELL_W = 24, CELL_H = 28, GLOW_CACHE = 32 };
enum { GRID_W = 2 * CELL_W + 2 * PAD, GRID_H = 2 * CELL_H + 2 * PAD };

/* A sprite's glow field, built once on the main thread from its assembled 1- or 4-cell HD coverage and immutable
 * afterwards, so replays only look it up. Light: squared distance (HD px) to the silhouette, 0 on it or beyond reach;
 * extra holds an armour halo's radius + 1 in half pixels from the sprite's centre. Under-glow: (1 - r)^0.6 in Q16, 0
 * on the silhouette or outside the ellipse. Commands hold a reference. */
struct GlowMask
{
	const RenderImage *image;
	Uint64 generation;
	bool large, hd;
	Uint8 category, ramp, width, height;
	unsigned int references;
	Uint32 last_use;
	union
	{
		struct { Uint8 distance[GRID_H][GRID_W], extra[GRID_H][GRID_W]; } light;
		Uint16 under[GRID_H][GRID_W];
	} field;
};

static GlowMask *glow_cache[GLOW_CACHE];
static Uint32 glow_uses;

static const int cells[4][3] = { { 0, 0, 0 }, { 1, 0, 1 }, { 0, 1, 19 }, { 1, 1, 20 } };

// A pickup art piece (pickup_art.h) is a whole 2x2-sized silhouette of its own.
static bool silhouette(const Sprite2_array *sheet, unsigned int index, bool large, bool hd, const RenderImage *piece,
                       Uint64 rows[2 * CELL_H])
{
	bool any = false;
	memset(rows, 0, sizeof(rows[0]) * 2 * CELL_H);
	if (piece)
	{
		for (int r = 0; r < 2 * CELL_H; ++r)
			for (int c = 0; c < 2 * CELL_W; ++c)
				if (piece->hd_coverage[r * 2 * CELL_W + c])
				{
					rows[r] |= (Uint64)1 << c;
					any = true;
				}
		return any;
	}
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
					rows[cells[k][1] * CELL_H + r] |= (Uint64)1 << (cells[k][0] * CELL_W + c);
					any = true;
				}
	}
	return any;
}

/* A capsule's light hue: the most common palette-5 hue row among its original pixels, leaving out the outline (pixels
 * next to uncovered ones), near-black and the grey row 0. */
static Uint8 capsule_hue(const Sprite2_array *sheet, unsigned int index, bool large)
{
	enum { W = CELL_W, H = CELL_H };  // logical 12x14 cells, assembled
	Uint8 pixels[H][W] = { { 0 } };
	bool covered[H + 2][W + 2] = { { false } };
	for (unsigned int k = 0; k < (large ? 4u : 1u); ++k)
	{
		const unsigned int cell = index + cells[k][2];
		if (cell == 0 || cell > sheet->count)
			continue;
		const RenderImage *image = &sheet->images[cell - 1];
		const Uint8 *coverage = image->pixels + image->width * image->height;
		for (int r = 0; r < image->height && r < H / 2; ++r)
			for (int c = 0; c < image->width && c < W / 2; ++c)
			{
				const int y = cells[k][1] * H / 2 + r, x = cells[k][0] * W / 2 + c;
				pixels[y][x] = image->pixels[r * image->width + c];
				covered[y + 1][x + 1] = coverage[r * image->width + c] != 0;
			}
	}
	unsigned int count[HUES] = { 0 };
	for (int y = 0; y < H; ++y)
		for (int x = 0; x < W; ++x)
			if (covered[y + 1][x + 1] && covered[y][x + 1] && covered[y + 2][x + 1] && covered[y + 1][x] &&
			    covered[y + 1][x + 2] && luma1000[pixels[y][x]] >= 40000)
				++count[pixels[y][x] >> 4];
	Uint8 best = CAPSULE_FALLBACK;
	for (unsigned int h = 1; h < HUES; ++h)
		if (count[h] > count[best] || (count[best] == 0 && count[h] > 0))
			best = h;
	return best;
}

static inline bool covered(const Uint64 *rows, int width, int height, int c, int r)
{
	return r >= 0 && r < height && c >= 0 && c < width && (rows[r] >> c & 1);
}

static unsigned int isqrt(unsigned int n)
{
	unsigned int r = 0;
	while ((r + 1) * (r + 1) <= n)
		++r;
	return r;
}

static void build_light(GlowMask *mask, const Uint64 *rows, GlowCategory category)
{
	enum { INF = 255, REACH2 = GLOW_REACH * GLOW_REACH };
	const int w = mask->width, h = mask->height, gw = w + 2 * PAD, gh = h + 2 * PAD;
	if (category == GLOW_RED)
	{
		for (int gy = 0; gy < gh; ++gy)
			for (int gx = 0; gx < gw; ++gx)
			{
				// Radius from the sprite's centre, in half pixels from pixel centres.
				const int dx = 2 * (gx - PAD) + 1 - w, dy = 2 * (gy - PAD) + 1 - h;
				const unsigned int r = isqrt((unsigned int)(dx * dx + dy * dy));
				mask->field.light.distance[gy][gx] = 0;
				mask->field.light.extra[gy][gx] = r <= GLOW_HALO && !covered(rows, w, h, gx - PAD, gy - PAD) ? r + 1 : 0;
			}
		return;
	}
	Uint8 vertical[GRID_H][GRID_W];
	for (int gy = 0; gy < gh; ++gy)
		for (int gx = 0; gx < gw; ++gx)
		{
			Uint8 best = INF;
			for (int dr = -GLOW_REACH; dr <= GLOW_REACH; ++dr)
				if (dr * dr < best && covered(rows, w, h, gx - PAD, gy - PAD + dr))
					best = dr * dr;
			vertical[gy][gx] = best;
		}
	for (int gy = 0; gy < gh; ++gy)
		for (int gx = 0; gx < gw; ++gx)
		{
			int d2 = INF;
			const bool on = covered(rows, w, h, gx - PAD, gy - PAD);
			if (!on)
				for (int dc = -GLOW_REACH; dc <= GLOW_REACH; ++dc)
					if (gx + dc >= 0 && gx + dc < gw && vertical[gy][gx + dc] != INF)
						d2 = MIN(d2, dc * dc + vertical[gy][gx + dc]);
			mask->field.light.distance[gy][gx] = d2 <= REACH2 ? d2 : 0;
			mask->field.light.extra[gy][gx] = 0;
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
	for (int gy = 0; gy < h0 + 2 * PAD; ++gy)
		for (int gx = 0; gx < w0 + 2 * PAD; ++gx)
		{
			const int c = gx - PAD, r = gy - PAD;
			mask->field.under[gy][gx] = 0;
			if (xmax < 0 || covered(rows, w0, h0, c, r))
				continue;
			const Sint64 ux = 2 * c - (xmin + xmax), uy = r - (ybottom + 1);
			const Sint64 num = wide ? 2500 * 81 * ux * ux + 3844 * w * w * uy * uy : 81 * ux * ux + 784 * uy * uy;
			const Sint64 index = 4096 * num / den;
			if (index < 4096)
				mask->field.under[gy][gx] = under_base[index];
		}
}

// The cached field of a sprite, built when first drawn; NULL when every slot is still referenced.
static GlowMask *glow_field(const Sprite2_array *sheet, unsigned int index, bool large, bool hd, const RenderImage *piece,
                            GlowCategory category)
{
	const RenderImage *image = piece ? piece : &sheet->images[index - 1];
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
	mask->ramp = category == GLOW_RED ? RAMP_RED : category == GLOW_GOLD ? RAMP_GOLD : category == GLOW_SPECIAL ? prism_ramps[0]
	           : capsule_hue(sheet, index, large);
	mask->width = large ? 2 * CELL_W : CELL_W;
	mask->height = large ? 2 * CELL_H : CELL_H;
	mask->last_use = ++glow_uses;
	if (!silhouette(sheet, index, large, hd, piece, rows))
		mask->width = 0;  // nothing to glow around
	else if (category == GLOW_ORANGE)
		build_under(mask, rows);
	else
		build_light(mask, rows, category);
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

/* glow-v2.md: light only lightens. A pixel takes the dimmest ramp step at least as bright as the ground plus the
 * light's strength, else on darker ground the brightest step if that still lightens it clearly; faint light is
 * dithered. Where the light vanishes on bright ground a faint darker edge in the ramp's hue hugs the silhouette; lava
 * gets a light one. */
static void draw_light(RenderTarget target, int bx, int by, const GlowMask *mask, unsigned int phase)
{
	const int gw = mask->width + 2 * PAD, gh = mask->height + 2 * PAD;
	const GlowRamp *ramp = &ramps[mask->ramp];
	const bool halo = mask->category == GLOW_RED, prism = mask->category == GLOW_SPECIAL;
	static const Uint8 bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
	for (int gy = 0; gy < gh; ++gy)
		for (int gx = 0; gx < gw; ++gx)
		{
			const int d2 = mask->field.light.distance[gy][gx], extra = mask->field.light.extra[gy][gx];
			if (d2 == 0 && extra == 0)
				continue;
			const int tx = bx - PAD + gx, ty = by - PAD + gy;
			if (prism)  // 7 frames per ramp, the next one dithered in over the 7
				ramp = &ramps[prism_ramps[(phase / 7 + (bayer[ty & 3][tx & 3] * 7 < (int)(phase % 7) * 16)) % 4]];
			const Sint64 q = halo ? halo_q[phase][extra - 1] : glow_q[phase][d2];
			if (q * 50 <= 65536)  // q <= 0.02
				continue;
			Uint8 *pixel = glow_pixel(target, tx, ty);
			if (!pixel)
				continue;
			const Uint8 ground = *pixel;
			const bool inner = d2 != 0 && d2 <= 4;
			if (inner && reddish(ground))
			{
				*pixel = ramp->light;
				continue;
			}
			const unsigned int lift = (unsigned int)((q * LIFT * 1000) >> 16), lt = (luma1000[ground] + lift + 999) / 1000;
			Uint8 out = lt < PICK ? ramp->pick[lt] : 0;
			const bool bright = luma1000[ground] >= 140000;
			// The halo's ramp stays dark, so on mid ground any lightening by its brightest step counts.
			if (!out && !bright && luma1000[ramp->brightest] >= luma1000[ground] + (halo ? 8000 : MIN(lift, 40000u)))
				out = ramp->brightest;
			if (!out)
			{
				// The brightest ramp step at least 40 luma darker than the ground: solid on the first pixel, dithered on
				// the second.
				if (inner && bright && (d2 <= 2 || ((tx + ty) & 1) == 0))
				{
					const Uint8 edge = ramp->below[(luma1000[ground] - 40000) / 1000];
					if (edge)
						*pixel = edge;
				}
				continue;
			}
			// The dithered fringe would only speckle the darker patches of bright ground.
			if (q * 100 < 16 * 65536 ? !bright && ((q * 100 < 8 * 65536 ? tx + 2 * ty : 2 * (tx + ty)) & 3) == 0 : true)
				*pixel = out;
		}
}

// underglow-spec.md, from the cached ellipse strengths.
static void draw_under(RenderTarget target, int bx, int by, const GlowMask *mask, unsigned int phase)
{
	const int gw = mask->width + 2 * PAD, gh = mask->height + 2 * PAD;
	for (int gy = 0; gy < gh; ++gy)
		for (int gx = 0; gx < gw; ++gx)
		{
			const Uint16 base = mask->field.under[gy][gx];
			if (base == 0)
				continue;
			const Sint64 q = (Sint64)base * under_pulse[phase] >> 16;
			if (q * 50 <= 65536)  // q <= 0.02
				continue;
			const int tx = bx - PAD + gx, ty = by - PAD + gy;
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
		draw_light(target, bx, by, mask, phase);
}

static void replay_glow(const RenderCommand *command, RenderTarget *target, RenderTarget *source)
{
	(void)source;
	draw_glow(*target, command->glow.x, command->glow.y, command->glow.mask, command->glow.category, command->glow.phase);
}

void pickup_glow_draw(SDL_Surface *surface, int x, int y, unsigned int enemy_type, bool large, const Sprite2_array *sheet,
                      unsigned int index, const RenderImage *piece)
{
	if (enemy_type > ENEMY_NUM || glow_category[enemy_type] == GLOW_NONE || index == 0 || index > sheet->count ||
	    render_world_target_muted(surface))
		return;
	const RenderTarget target = render_target(surface);
	if (target.scale != 2)
		return;
	const GlowCategory category = glow_category[enemy_type];
	const RenderImage *image = &sheet->images[index - 1];
	if (piece)
		large = true;
	GlowMask *mask = glow_field(sheet, index, large, piece || (image->hd_pixels && (image->content_override || hd_art_enabled)),
	                            piece, category);
	if (!mask || mask->width == 0)
		return;
	const unsigned int phase = glow_clock % GLOW_PERIOD;
	const int bx = large ? x - 6 : x, by = large ? y - 7 : y, margin = (PAD + 1) / 2;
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
