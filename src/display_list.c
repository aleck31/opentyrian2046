#include "display_list.h"
#include "wide_polish.h"
#include "diagnostics.h"
#include "dev_harness.h"

#include <stdlib.h>
#include <string.h>

typedef struct
{
	RenderCommand *commands;
	size_t count, capacity;
} CommandStream;

enum { STREAM_LIMIT = 1 << 18 };

static CommandStream playfield, previous, hud;
static bool recording, history_pending, present_scope, classic_visible = true;
static unsigned int suspended;
static Uint32 ordinal, previous_limit;
static size_t high_water;
static RenderReplay replays[RENDER_OP_COUNT];
static unsigned int neighbour_effects;

// Orders wrap; streams never hold commands 2^31 apart.
static bool order_before(Uint32 a, Uint32 b)
{
	return (Sint32)(a - b) < 0;
}

static void unpin(Uint8 layer)
{
	if (layer >= RENDER_LAYER_SLOT)
		SDL_DestroySurface(render_slot_target(layer - RENDER_LAYER_SLOT)->surface);
}

static void consume_stream(CommandStream *stream, size_t count)
{
	for (size_t i = 0; i < count; ++i)
	{
		RenderCommand *command = &stream->commands[i];
		if (command->op == RENDER_OP_BLIT || command->op == RENDER_OP_HUD_BLIT)
			render_planes_release(&command->blit.planes);
		else if (command->op == RENDER_OP_GLOW)
			pickup_glow_release(command->glow.mask);
		unpin(command->layer);
		if (command->source != command->layer)
			unpin(command->source);
	}
	stream->count -= count;
	if (stream->count)
		memmove(stream->commands, stream->commands + count, stream->count * sizeof(*stream->commands));
}

static void clear_stream(CommandStream *stream)
{
	consume_stream(stream, stream->count);
}

Uint8 render_layer_of(SDL_Surface *surface)
{
	RenderTarget *target = render_target_ref(surface);
	if (target == render_context.game) return RENDER_LAYER_GAME;
	if (target == render_context.scratch) return RENDER_LAYER_SCRATCH;
	if (target == render_context.display) return RENDER_LAYER_DISPLAY;
	if (target == render_context.wide) return RENDER_LAYER_WIDE;
	return RENDER_LAYER_SLOT + render_target_slot(surface);
}

RenderTarget *render_layer_target(Uint8 layer)
{
	RenderTarget *target;
	switch (layer)
	{
	case RENDER_LAYER_GAME: target = render_context.game; break;
	case RENDER_LAYER_SCRATCH: target = render_context.scratch; break;
	case RENDER_LAYER_DISPLAY: target = render_context.display; break;
	case RENDER_LAYER_WIDE: target = render_context.wide; break;
	case RENDER_LAYER_PRESENT: target = render_context.present; break;
	default: target = render_slot_target(layer - RENDER_LAYER_SLOT); break;
	}
	if (!target) abort();
	return target;
}

static bool box_misses(RenderBox box, const RenderTarget *target)
{
	return box.x1 <= target->origin.x || box.y1 <= target->origin.y ||
	       box.x0 >= target->origin.x + target->width || box.y0 >= target->origin.y + target->height;
}

static void replay_command(const RenderCommand *command)
{
	RenderTarget *target = render_layer_target(command->layer), *source = NULL;
	const bool visible = command->flags & RENDER_COMMAND_CLASSIC_VISIBLE;
	// Wide cameras show what the classic camera skips; classic targets drop those commands.
	if (!(visible || target->camera))
		return;
	SDL_Point target_origin = target->origin, source_origin = {0};
	target->origin = (SDL_Point){ command->origin[0], command->origin[1] };
	if (command->source != command->layer)
	{
		source = render_layer_target(command->source);
		source_origin = source->origin;
		source->origin = (SDL_Point){ command->source_origin[0], command->source_origin[1] };
	}
	else
		source = target;
	if (!box_misses(command->box, target))
	{
		if (command->op == RENDER_OP_WAVE || command->op == RENDER_OP_DARKEN)
			++neighbour_effects;
		render_hidden = !visible;
#ifdef OPENTYRIAN_DEV_HARNESS
		Uint64 op_started = dev_harness_profile_ops ? SDL_GetPerformanceCounter() : 0;
#endif
		replays[command->op](command, target, source);
#ifdef OPENTYRIAN_DEV_HARNESS
		if (dev_harness_profile_ops)
			dev_harness_profile_op(command->op, command->layer,
			                       command->op == RENDER_OP_BLIT || command->op == RENDER_OP_HUD_BLIT ? command->blit.effect + 1 :
			                       command->op == RENDER_OP_WAVE ? (command->args[0] ? 10 : 11) : 0,
			                       op_started);
#endif
		render_hidden = false;
	}
	target->origin = target_origin;
	if (source != target) source->origin = source_origin;
}

// Replays `field` merged with HUD patches up to `limit`; history-only replays skip the frame's present-scope commands.
static void replay_streams(CommandStream *field, bool bounded, Uint32 limit, bool presented)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
#ifdef OPENTYRIAN_DEV_HARNESS
	if (field->count) dev_harness_replay_stall();
#endif
	bool was_recording = recording;
	recording = false;
	size_t p = 0, h = 0;
	while (p < field->count || (h < hud.count && (!bounded || !order_before(limit, hud.commands[h].order))))
	{
		const bool take_hud = !(h == hud.count || (bounded && order_before(limit, hud.commands[h].order)) ||
		                        (p < field->count && order_before(field->commands[p].order, hud.commands[h].order)));
		const RenderCommand *command = take_hud ? &hud.commands[h++] : &field->commands[p++];
		if (presented || !(command->flags & RENDER_COMMAND_PRESENT))
			replay_command(command);
	}
	clear_stream(field);
	consume_stream(&hud, h);
	recording = was_recording;
}

bool display_list_recording(void)
{
	return recording && suspended == 0;
}

bool display_list_history_pending(void)
{
	return history_pending;
}

bool display_list_take_neighbour_effects(void)
{
	const bool any = neighbour_effects != 0;
	neighbour_effects = 0;
	return any;
}

static Sint16 clamp16(int value)
{
	return value < INT16_MIN ? INT16_MIN : value > INT16_MAX ? INT16_MAX : value;
}

RenderCommand *display_list_record_layers(RenderOp op, RenderReplay replay, Uint8 target, Uint8 source, const int *args, unsigned int count, bool history, RenderBox box)
{
	if (!display_list_recording())
		return NULL;
	assert(op < RENDER_OP_COUNT && (!replays[op] || replays[op] == replay));
	replays[op] = replay;
	// A newly enabled temporal effect needs the last skipped scene as its history.
	if (history && previous.count)
		replay_streams(&previous, true, previous_limit, false);
	assert(count <= COUNTOF(((RenderCommand *)0)->args));
	const RenderTarget *destination = render_layer_target(target), *origin_source = render_layer_target(source);
	const bool retained = target == RENDER_LAYER_DISPLAY || target == RENDER_LAYER_WIDE || destination->retained;
	CommandStream *stream = !present_scope && retained ? &hud : &playfield;
	if (stream->count == stream->capacity)
	{
		stream->capacity = stream->capacity ? stream->capacity * 2 : 256;
		stream->commands = realloc(stream->commands, stream->capacity * sizeof(*stream->commands));
		if (!stream->commands) abort();
	}
	RenderCommand *command = &stream->commands[stream->count++];
	*command = (RenderCommand){ .order = ++ordinal, .op = op, .layer = target, .source = source,
		.flags = (classic_visible ? RENDER_COMMAND_CLASSIC_VISIBLE : 0) | (present_scope ? RENDER_COMMAND_PRESENT : 0),
		.origin = { clamp16(destination->origin.x), clamp16(destination->origin.y) },
		.source_origin = { clamp16(origin_source->origin.x), clamp16(origin_source->origin.y) },
		.box = box };
	if (target >= RENDER_LAYER_SLOT) ++destination->surface->refcount;
	if (source >= RENDER_LAYER_SLOT && source != target) ++origin_source->surface->refcount;
	for (unsigned int i = 0; i < count; ++i)
		command->args[i] = clamp16(args[i]);
	history_pending |= history;
	const size_t total = playfield.count + previous.count + hud.count;
	if (total > high_water)
	{
		high_water = total;
		if ((high_water & (high_water - 1)) == 0 && high_water >= 4096)
			SDL_Log("Display list high-water: %zu commands (%zu bytes each)", high_water, sizeof(RenderCommand));
	}
	if (stream->count >= STREAM_LIMIT)
	{
		// A loop presenting without suspending recording would otherwise grow without bound.
		SDL_Log("Display list exceeded %d commands; flushing", STREAM_LIMIT);
		assert(false);
		display_list_replay();
		return NULL;
	}
	return command;
}

RenderCommand *display_list_record(RenderOp op, RenderReplay replay, SDL_Surface *target, SDL_Surface *source, const int *args, unsigned int count, bool history, RenderBox box)
{
	if (!display_list_recording())
		return NULL;
	const Uint8 layer = render_layer_of(target);
	return display_list_record_layers(op, replay, layer, source ? render_layer_of(source) : layer, args, count, history, box);
}

void display_list_replay(void)
{
	replay_streams(&playfield, false, 0, true);
	clear_stream(&previous);
	history_pending = false;
}

void display_list_begin_tick(void)
{
	assert(!suspended);
	if (history_pending)
	{
		// The last tick was not presented; its scene is history for this one, not a frame.
		replay_streams(&playfield, false, 0, false);
		clear_stream(&previous);
		history_pending = false;
	}
	else
	{
		clear_stream(&previous);
		CommandStream empty = previous;
		previous = playfield;
		playfield = empty;
		previous_limit = ordinal;
	}
	recording = true;
	present_scope = false;
	classic_visible = true;
	render_hidden = false;
#ifdef OPENTYRIAN_DEV_HARNESS
	history_pending |= dev_harness_force_history();
#endif
}

void display_list_finish_tick(void)
{
	recording = false;
}

void display_list_reset(void)
{
	display_list_replay();
	recording = false;
	present_scope = false;
	classic_visible = true;
	render_hidden = false;
}

void display_list_suspend(void)
{
	if (!suspended) display_list_replay();
	++suspended;
}

void display_list_resume(void)
{
	assert(suspended);
	--suspended;
}

void display_list_present_scope(bool present)
{
	present_scope = present;
}

void display_list_classic_visible(bool visible)
{
	classic_visible = visible;
	render_hidden = !visible;
}

#ifdef OPENTYRIAN_DEV_HARNESS
#include "backgrnd.h"
#include "mtrand.h"
#include "tyrian2.h"
#include "vga256d.h"
#include "video.h"
#include <stdio.h>

static void require_pixel(SDL_Surface *surface, int x, int y, Uint8 color)
{
	RenderTarget target = render_target(surface);
	Uint8 *pixel = render_row(target, y, 0) + x * target.scale;
	for (int dy = 0; dy < target.scale; ++dy)
		for (int dx = 0; dx < target.scale; ++dx)
			if (pixel[dy * target.physical_pitch + dx] != color) abort();
}

static void fixture_hidden_enemies(SDL_Surface *surface)
{
	struct JE_SingleEnemyType saved[25];
	JE_byte saved_available[25];
	memcpy(saved, enemy, sizeof(saved));
	memcpy(saved_available, enemyAvail, sizeof(saved_available));
	SDL_Surface *saved_screen = VGAScreen;
	JE_word saved_map_offset = tempMapXOfs, saved_move = tempBackMove;
	int saved_player_x = player[0].x;
	memset(enemy, 0, sizeof(saved));
	memset(enemyAvail, 1, sizeof(saved_available));
	VGAScreen = surface;
	tempMapXOfs = tempBackMove = 0;
	player[0].x = 100;
	enemyAvail[0] = 0;
	Uint8 pixel = 1, coverage = 1;
	RenderImage image = {0};
	render_image_init(&image, 1, 1, &pixel, &coverage);
	Sprite2_array bank = { .count = 1, .images = &image };
	const int cycles[] = { 0, 21, 1, 1 };
	for (unsigned int test = 0; test < COUNTOF(cycles); ++test)
	{
		enemy[0] = (struct JE_SingleEnemyType){ .ex = -40, .enemycycle = cycles[test], .aniactive = 1, .filter = 0x90, .sprite2s = &bank };
		enemy[0].egr[0] = test == 2 ? 999 : 1;
		struct JE_SingleEnemyType before = enemy[0];
		unsigned long long rng = mt_state_hash();
		display_list_begin_tick();
		JE_drawEnemy(25);
		if (memcmp(&enemy[0], &before, sizeof(before)) || enemyAvail[0] != 0 || player[0].x != 100 || mt_state_hash() != rng) abort();
		if (playfield.count != (test == 3 ? 1 : 0)) abort();
		if (test == 3 && ((playfield.commands[0].flags & RENDER_COMMAND_CLASSIC_VISIBLE) || playfield.commands[0].blit.x != -40)) abort();
		display_list_finish_tick();
		display_list_replay();
		if (memcmp(&enemy[0], &before, sizeof(before)) || mt_state_hash() != rng) abort();
	}
	render_image_free(&image);
	memcpy(enemy, saved, sizeof(saved));
	memcpy(enemyAvail, saved_available, sizeof(saved_available));
	VGAScreen = saved_screen;
	tempMapXOfs = saved_map_offset;
	tempBackMove = saved_move;
	player[0].x = saved_player_x;
}

void display_list_fixture(void)
{
	RenderContext saved = render_context;
	for (int scale = 1; scale <= 2; ++scale)
	{
		SDL_Surface *field = render_create_target(320, 200, scale);
		SDL_Surface *display = render_create_target(320, 200, scale);
		SDL_Surface *scratch = render_create_target(320, 200, scale);
		render_context.game = render_target_ref(field);
		render_context.display = render_target_ref(display);
		render_context.scratch = render_target_ref(scratch);
		Uint8 pixel = 7, coverage = 1;
		RenderImage image = {0};
		render_image_init(&image, 1, 1, &pixel, &coverage);
		Uint64 old_generation = image.generation;
		// Layer commands resolve the camera's surface at replay; slot commands pin theirs; origins are captured.
		SDL_Surface *pinned = render_create_target(320, 200, scale);
		render_target_ref(field)->origin = (SDL_Point){4, 3};
		render_target_ref(pinned)->origin = (SDL_Point){4, 3};
		display_list_begin_tick();
		render_blit(field, 14, 13, &image, RENDER_COPY, 0, 0, true);
		render_blit(pinned, 14, 13, &image, RENDER_COPY, 0, 0, true);
		display_list_classic_visible(false);
		render_blit(field, 15, 13, &image, RENDER_COPY, 0, 0, true);
		display_list_classic_visible(true);
		render_image_free(&image);
		pixel = 9;
		render_image_init(&image, 1, 1, &pixel, &coverage);
		if (image.generation == old_generation) abort();
		render_target_ref(field)->origin = (SDL_Point){80, 90};
		render_target_ref(pinned)->origin = (SDL_Point){80, 90};
		++pinned->refcount;
		SDL_DestroySurface(pinned);
		display_list_finish_tick();
		display_list_replay();
		require_pixel(field, 10, 10, 7);
		require_pixel(field, 11, 10, 0);
		require_pixel(pinned, 10, 10, 7);
		if (render_target_ref(field)->origin.x != 80 || render_target_ref(pinned)->origin.x != 80) abort();
		SDL_DestroySurface(pinned);
		render_target_ref(field)->origin = (SDL_Point){0, 0};
		display_list_begin_tick();
		render_blit(field, 20, 20, &image, RENDER_COPY, 0, 0, true);
		render_context.game = render_target_ref(scratch);
		display_list_finish_tick();
		display_list_replay();
		require_pixel(scratch, 20, 20, 9);
		require_pixel(field, 20, 20, 0);
		render_context.game = render_target_ref(field);
		render_fill(scratch, 0, 0, 320, 200, 0);
		render_image_free(&image);

		display_list_begin_tick();
		render_fill(display, 290, 20, 1, 1, 0x1c);
		render_fill(field, 0, 0, 320, 200, 3);
		display_list_finish_tick();
		display_list_begin_tick();
		JE_barShade(display, 290, 20, 290, 20);
		render_fill(field, 0, 0, 320, 200, 4);
		display_list_finish_tick();
		display_list_begin_tick();
		JE_barBright(display, 290, 20, 290, 20);
		render_fill(field, 0, 0, 320, 200, 5);
		display_list_finish_tick();
		require_pixel(field, 0, 0, 0);
		display_list_replay();
		require_pixel(display, 290, 20, 0x18);
		require_pixel(field, 0, 0, 5);

		display_list_begin_tick();
		render_fill(field, 0, 0, 320, 200, 10);
		render_fill(display, 291, 20, 1, 1, 12);
		display_list_finish_tick();
		display_list_begin_tick();
		render_fill(scratch, 0, 0, 320, 200, 6);
		blur_filter(field, scratch);
		require_pixel(field, 0, 0, 10);
		require_pixel(display, 291, 20, 12);
		display_list_finish_tick();
		display_list_begin_tick();
		require_pixel(field, 0, 0, 8);
		render_fill(scratch, 0, 0, 320, 200, 2);
		blur_filter(field, scratch);
		display_list_finish_tick();
		display_list_replay();
		require_pixel(field, 0, 0, 5);

		display_list_begin_tick();
		render_fill(field, 0, 0, 320, 200, 11);
		display_list_suspend();
		require_pixel(field, 0, 0, 11);
		render_fill(field, 0, 0, 1, 1, 13);
		display_list_resume();
		render_fill(field, 1, 0, 1, 1, 14);
		display_list_finish_tick();
		display_list_replay();
		require_pixel(field, 0, 0, 13);
		require_pixel(field, 1, 0, 14);
		fixture_hidden_enemies(field);
		display_list_reset();
		SDL_DestroySurface(field);
		SDL_DestroySurface(display);
		SDL_DestroySurface(scratch);
	}
	render_context = saved;
	printf("Display list: replay-time layers, pinned slots, captured origins, retained HUD, latest scene, history transitions, bank/surface lifetimes and hidden enemy cycles pass at both densities; %zu-byte commands\n", sizeof(RenderCommand));
}
#endif
