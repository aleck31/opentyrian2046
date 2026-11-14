#include "pickup_art.h"

#include "hd_assets.h"

typedef struct { Uint16 slot; bool large; } PickupPiece;

#include "pickup_art_table.h"

static RenderImage pieces[PICKUP_PIECES];
static bool tried, loaded;

static bool art_ready(void)
{
	if (!tried)
	{
		tried = true;
		HDUiPiece expected[PICKUP_PIECES];
		for (unsigned int i = 0; i < PICKUP_PIECES; ++i)
		{
			expected[i] = (HDUiPiece){ 0, pickup_pieces[i].slot, 24, 28 };
		}
		// A missing or rejected file keeps the 1x pickups; hd_ui_load logs why, once.
		loaded = hd_ui_load("pickups2046.hd2", PICKUP_ART_IDENTITY, expected, PICKUP_PIECES, pieces);
	}
	return loaded;
}

const RenderImage *pickup_art_piece(const Sprite2_array *sheet, unsigned int slot, bool *large)
{
	if (sheet != &spriteSheet11 || !hd_art_enabled || !art_ready())
		return NULL;
	for (unsigned int i = 0; i < PICKUP_PIECES; ++i)
		if (pickup_pieces[i].slot == slot)
		{
			*large = pickup_pieces[i].large;
			return &pieces[i];
		}
	return NULL;
}

#ifdef OPENTYRIAN_DEV_HARNESS
void pickup_art_each(void (*visit)(unsigned int slot, bool large, const RenderImage *image))
{
	if (art_ready())
		for (unsigned int i = 0; i < PICKUP_PIECES; ++i)
			visit(pickup_pieces[i].slot, pickup_pieces[i].large, &pieces[i]);
}
#endif
