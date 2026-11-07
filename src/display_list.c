#include "display_list.h"
#include "diagnostics.h"

#include <stdlib.h>
#include <string.h>

typedef struct
{
	RenderCommand *commands;
	size_t count, capacity;
} CommandStream;

static CommandStream playfield, previous, hud;
static bool recording, history_pending, present_scope, classic_visible = true;
static unsigned int suspended;
static Uint64 ordinal, previous_limit;

static void consume_stream(CommandStream *stream, size_t count)
{
	for (size_t i = 0; i < count; ++i)
	{
		render_image_release(&stream->commands[i].image);
		SDL_DestroySurface(stream->commands[i].target.surface);
		if (stream->commands[i].source.surface)
			SDL_DestroySurface(stream->commands[i].source.surface);
	}
	stream->count -= count;
	if (stream->count)
		memmove(stream->commands, stream->commands + count, stream->count * sizeof(*stream->commands));
}

static void clear_stream(CommandStream *stream)
{
	consume_stream(stream, stream->count);
}

static void replay_command(const RenderCommand *command)
{
	RenderTarget *target = render_target_ref(command->target.surface), *source = NULL;
	if (target->generation != command->target.generation) abort();
	SDL_Point target_origin = target->origin, source_origin = {0};
	if (command->source.surface)
	{
		source = render_target_ref(command->source.surface);
		if (source->generation != command->source.generation) abort();
		source_origin = source->origin;
		source->origin = command->source.origin;
	}
	target->origin = command->target.origin;
	if (command->classic_visible)
		command->replay(command);
	target->origin = target_origin;
	if (source) source->origin = source_origin;
}

static void replay_streams(CommandStream *field, Uint64 limit)
{
	DIAGNOSTIC_SCOPE(DIAG_COMPOSITION);
	bool was_recording = recording;
	recording = false;
	size_t p = 0, h = 0;
	while (p < field->count || (h < hud.count && hud.commands[h].order <= limit))
	{
		const RenderCommand *command = h == hud.count || hud.commands[h].order > limit || (p < field->count && field->commands[p].order < hud.commands[h].order) ? &field->commands[p++] : &hud.commands[h++];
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

RenderCommand *display_list_record(RenderReplay replay, SDL_Surface *target, SDL_Surface *source, const int *args, unsigned int count, bool history)
{
	if (!display_list_recording())
		return NULL;
	// A newly enabled temporal effect needs the last skipped scene as its history.
	if (history && previous.count)
		replay_streams(&previous, previous_limit);
	assert(count <= COUNTOF(((RenderCommand *)0)->args));
	CommandStream *stream = !present_scope && render_context.display && target == render_context.display->surface ? &hud : &playfield;
	if (stream->count == stream->capacity)
	{
		stream->capacity = stream->capacity ? stream->capacity * 2 : 256;
		stream->commands = realloc(stream->commands, stream->capacity * sizeof(*stream->commands));
		if (!stream->commands) abort();
	}
	RenderCommand *command = &stream->commands[stream->count++];
	*command = (RenderCommand){ .replay = replay, .target = render_target(target), .order = ++ordinal, .classic_visible = classic_visible };
	++target->refcount;
	if (source)
	{
		command->source = render_target(source);
		++source->refcount;
	}
	memcpy(command->args, args, count * sizeof(*args));
	history_pending |= history;
	return command;
}

void display_list_replay(void)
{
	replay_streams(&playfield, UINT64_MAX);
	clear_stream(&previous);
	history_pending = false;
}

void display_list_begin_tick(void)
{
	assert(!suspended);
	if (history_pending)
		display_list_replay();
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
		if (test == 3 && (playfield.commands[0].classic_visible || playfield.commands[0].args[0] != -40)) abort();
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
		render_target_ref(field)->origin = (SDL_Point){4, 3};
		display_list_begin_tick();
		render_blit(field, 14, 13, &image, RENDER_COPY, 0, 0, true);
		display_list_classic_visible(false);
		render_blit(field, 15, 13, &image, RENDER_COPY, 0, 0, true);
		display_list_classic_visible(true);
		render_image_free(&image);
		pixel = 9;
		render_image_init(&image, 1, 1, &pixel, &coverage);
		if (image.generation == old_generation) abort();
		render_target_ref(field)->origin = (SDL_Point){80, 90};
		render_context.game = render_target_ref(scratch);
		++field->refcount;
		SDL_DestroySurface(field);
		display_list_finish_tick();
		display_list_replay();
		require_pixel(field, 10, 10, 7);
		require_pixel(field, 11, 10, 0);
		if (render_target_ref(field)->origin.x != 80) abort();
		render_target_ref(field)->origin = (SDL_Point){0, 0};
		render_context.game = render_target_ref(field);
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
	puts("Display list: retained HUD, latest scene, history transitions, immutable aliases/origins, bank/surface lifetimes and hidden enemy cycles pass at both densities");
}
#endif
