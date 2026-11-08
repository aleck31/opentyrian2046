#include "wide_polish.h"

#include "display_list.h"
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
