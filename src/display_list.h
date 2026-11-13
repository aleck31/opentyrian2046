#ifndef DISPLAY_LIST_H
#define DISPLAY_LIST_H

#include "render.h"

// Logical layers resolve to surfaces when a command replays; camera switches flush first, so they bind like the recording camera.
typedef enum
{
	RENDER_LAYER_GAME,     // the camera's world surface (game_screen)
	RENDER_LAYER_SCRATCH,  // the camera's second world surface (VGAScreen2)
	RENDER_LAYER_DISPLAY,  // the classic display and its retained HUD (VGAScreenSeg)
	RENDER_LAYER_WIDE,     // the wide display and its retained HUD
	RENDER_LAYER_PRESENT,  // the display the camera presents into
	RENDER_LAYER_SLOT,     // RENDER_LAYER_SLOT + n: registry slot n, pinned until replay
} RenderLayer;

typedef enum
{
	RENDER_OP_FILL, RENDER_OP_COPY, RENDER_OP_BLIT, RENDER_OP_PIXEL, RENDER_OP_RECTANGLE, RENDER_OP_SHADE,
	RENDER_OP_STAR, RENDER_OP_SUPERPIXEL, RENDER_OP_DARKEN, RENDER_OP_FILTER, RENDER_OP_WAVE, RENDER_OP_BLUR,
	RENDER_OP_PRESENT, RENDER_OP_LIGHTING, RENDER_OP_HUD_FILL, RENDER_OP_HUD_BLIT, RENDER_OP_HUD_COPY, RENDER_OP_GLOW,
	RENDER_OP_COUNT
} RenderOp;

// Half-open bounds in the target's logical coordinates; effects that cover the target use RENDER_BOX_ALL.
typedef struct { Sint16 x0, y0, x1, y1; } RenderBox;
#define RENDER_BOX_ALL ((RenderBox){ INT16_MIN, INT16_MIN, INT16_MAX, INT16_MAX })

// Bounds of a span draw; unclipped spans that cross a classic row end cover the neighbouring rows.
RenderBox render_span_box(SDL_Surface *surface, int x, int y, int width, int height, bool clip);

enum { RENDER_COMMAND_CLASSIC_VISIBLE = 1, RENDER_COMMAND_PRESENT = 2 };

typedef struct RenderCommand RenderCommand;
typedef struct GlowMask GlowMask;
typedef void (*RenderReplay)(const RenderCommand *command, RenderTarget *target, RenderTarget *source);

struct RenderCommand
{
	Uint32 order;
	Uint8 op, layer, source, flags;
	Sint16 origin[2], source_origin[2];
	RenderBox box;
	union
	{
		Sint16 args[12];
		struct
		{
			Sint16 x, y;
			Uint8 effect, hue;
			Sint8 value;
			bool clip;
			RenderPlanes planes;
		} blit;
		struct
		{
			Sint16 x, y;
			Uint8 category, phase;
			GlowMask *mask;  // a cached field the command references until it is consumed
		} glow;
	};
};

// Gameplay records immutable draws; replay never advances simulation or consumes input.
void display_list_begin_tick(void);
void display_list_finish_tick(void);
void display_list_replay(void);
void display_list_reset(void);
void display_list_suspend(void);
void display_list_resume(void);
// Present-scope commands draw the camera's frame and are skipped when a skipped tick replays only as history.
void display_list_present_scope(bool present);
// Hidden draws retain their world coordinates; only camera targets show them.
void display_list_classic_visible(bool visible);
bool display_list_recording(void);
bool display_list_history_pending(void);
// Whether a wave or darkening command replayed since the last call: their wide crop reads wide neighbours.
bool display_list_take_neighbour_effects(void);
// Threads composing frames now; see the policy in display_list.c.
int display_list_participants(void);
Uint8 render_layer_of(SDL_Surface *surface);
RenderTarget *render_layer_target(Uint8 layer);
RenderCommand *display_list_record(RenderOp op, RenderReplay replay, SDL_Surface *target, SDL_Surface *source, const int *args, unsigned int count, bool history, RenderBox box);
RenderCommand *display_list_record_layers(RenderOp op, RenderReplay replay, Uint8 target, Uint8 source, const int *args, unsigned int count, bool history, RenderBox box);
#ifdef OPENTYRIAN_DEV_HARNESS
void display_list_fixture(void);
#endif

#endif
