#include "display_list.h"
#include "wide_polish.h"
#include "diagnostics.h"
#include "dev_harness.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif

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

// Whether a command draws at all: wide cameras show what the classic camera skips, and the box must meet the target.
static bool command_draws(const RenderCommand *command, const RenderTarget *target)
{
	if (!(command->flags & RENDER_COMMAND_CLASSIC_VISIBLE || target->camera))
		return false;
	RenderTarget captured = *target;
	captured.origin = (SDL_Point){ command->origin[0], command->origin[1] };
	return !box_misses(command->box, &captured);
}

// Replays a command on its whole target, with the origins it was recorded with.
static void replay_full(const RenderCommand *command)
{
	RenderTarget *target = render_layer_target(command->layer), *source = target;
	SDL_Point target_origin = target->origin, source_origin = {0};
	target->origin = (SDL_Point){ command->origin[0], command->origin[1] };
	if (command->source != command->layer)
	{
		source = render_layer_target(command->source);
		source_origin = source->origin;
		source->origin = (SDL_Point){ command->source_origin[0], command->source_origin[1] };
	}
	render_hidden = !(command->flags & RENDER_COMMAND_CLASSIC_VISIBLE);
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
	target->origin = target_origin;
	if (source != target) source->origin = source_origin;
}

static void count_effect(const RenderCommand *command)
{
	if (command->op == RENDER_OP_WAVE || command->op == RENDER_OP_DARKEN)
		++neighbour_effects;
}

static void replay_command(const RenderCommand *command)
{
	if (!command_draws(command, render_layer_target(command->layer)))
		return;
	count_effect(command);
	replay_full(command);
}

/* --- Parallel composition ---
 * Up to MAX_PARTICIPANTS threads, the main thread and persistent workers, replay a frame's commands together. The plan
 * is a sequence of phases separated by barriers: a run of band-local commands, or one cross, subrow or lone command.
 * A phase splits into tasks that the participants pull from the phase's atomic counter:
 *  - band-local runs and cross commands split every target into `chunks` row chunks [c h / C, (c + 1) h / C); a task
 *    replays the phase's commands on one chunk in command order. Band-local commands write and read only their chunk's
 *    rows of targets of one geometry; cross commands (present, lighting) write their chunk of the destination from any
 *    rows of a source that earlier phases completed;
 *  - subrow commands (the wave, darkening) are recurrences within each subpixel plane; a task computes the planes of one
 *    subpixel row on the whole target, so threads never share a cache line;
 *  - every other command is one task.
 * Which thread runs which task never changes the bytes, so every participant count gives the same frame. */
enum { MAX_PARTICIPANTS = 4, DEFAULT_CHUNKS_PER_PARTICIPANT = 3, ADAPT_FRAMES = 35, TRY_WINDOWS = 8, MAX_TRY_WINDOWS = 256 };
typedef enum { PHASE_BAND, PHASE_CROSS, PHASE_SUBROWS, PHASE_ALONE } PhaseKind;
typedef struct { Uint8 kind; Uint32 first, count; int tasks; atomic_int next; } Phase;

static const RenderCommand **plan;
static Phase *phases;
static size_t plan_count, plan_capacity, phase_count, phase_capacity;
static int participants = 1, max_participants, workers, chunks_per_participant;
static bool fixed_participants;
static double budget_ms = 7.0;
static Uint64 frame_composition_ns, window_ns;
static unsigned int window_frames, try_wait = TRY_WINDOWS, windows_until_try;
static double trial_baseline_ms;
static SDL_Semaphore *wake[MAX_PARTICIPANTS];
// C11 atomics, which thread sanitizers see; SDL's live in the SDL library. Each has its own cache line.
static _Alignas(64) atomic_int barrier_arrived;
static _Alignas(64) atomic_int barrier_generation;
static _Alignas(64) atomic_int frames_published;
static SDL_Mutex *barrier_mutex;
static SDL_Condition *barrier_released;
// Published before the workers wake; read-only until the frame's last barrier.
static const RenderCommand *const *frame_plan;
static Phase *frame_phases;
static size_t frame_phase_count;
static int frame_participants, frame_chunks;

static bool same_geometry(const RenderTarget *a, const RenderTarget *b)
{
	return a->width == b->width && a->height == b->height && a->scale == b->scale;
}

static PhaseKind phase_kind(const RenderCommand *command, const RenderTarget *target)
{
	switch (command->op)
	{
	case RENDER_OP_FILL: case RENDER_OP_BLIT: case RENDER_OP_PIXEL: case RENDER_OP_STAR: case RENDER_OP_SUPERPIXEL:
	case RENDER_OP_HUD_FILL: case RENDER_OP_HUD_BLIT:
		// The kernels clip to the target and read only the pixels they write.
		return PHASE_BAND;
	case RENDER_OP_FILTER:
		// Pointwise over a camera's world surface; other targets keep the fixed classic rows.
		return target->camera ? PHASE_BAND : PHASE_ALONE;
	case RENDER_OP_HUD_COPY: case RENDER_OP_BLUR:
		// Pointwise between two surfaces of one geometry, which share their chunks.
		return same_geometry(target, render_layer_target(command->source)) ? PHASE_BAND : PHASE_ALONE;
	case RENDER_OP_PRESENT: case RENDER_OP_LIGHTING:
		return PHASE_CROSS;
	case RENDER_OP_WAVE: case RENDER_OP_DARKEN:
		return target->camera ? PHASE_SUBROWS : PHASE_ALONE;
	default:
		// Copies, rectangles and shading test or address the whole target.
		return PHASE_ALONE;
	}
}

static void chunk_view(RenderTarget *view, const RenderTarget *target, SDL_Point origin, int chunk)
{
	const int y0 = target->height * chunk / frame_chunks, y1 = target->height * (chunk + 1) / frame_chunks;
	*view = *target;
	view->pixels += (size_t)y0 * target->scale * target->physical_pitch;
	view->height = y1 - y0;
	view->origin = (SDL_Point){ origin.x, origin.y + y0 };
}

// Replays a command on row chunk `chunk` of its target; the source is the same chunk, or the whole surface when `whole_source`.
static void replay_chunk(const RenderCommand *command, int chunk, bool whole_source)
{
	RenderTarget view, source_view;
	chunk_view(&view, render_layer_target(command->layer), (SDL_Point){ command->origin[0], command->origin[1] }, chunk);
	if (view.height <= 0 || command->box.y1 <= view.origin.y || command->box.y0 >= view.origin.y + view.height)
		return;
	RenderTarget *source = &view;
	if (command->source != command->layer)
	{
		const RenderTarget *target = render_layer_target(command->source);
		const SDL_Point origin = { command->source_origin[0], command->source_origin[1] };
		if (whole_source)
		{
			source_view = *target;
			source_view.origin = origin;
		}
		else
			chunk_view(&source_view, target, origin, chunk);
		source = &source_view;
	}
	render_hidden = !(command->flags & RENDER_COMMAND_CLASSIC_VISIBLE);
	render_override_targets(&view, source == &view ? NULL : source);
	replays[command->op](command, &view, source);
	render_override_targets(NULL, NULL);
	render_hidden = false;
}

// Replays a command on its whole target and source with their captured origins, leaving the registry unchanged.
static void replay_whole(const RenderCommand *command)
{
	RenderTarget view = *render_layer_target(command->layer), source_view;
	view.origin = (SDL_Point){ command->origin[0], command->origin[1] };
	RenderTarget *source = &view;
	if (command->source != command->layer)
	{
		source_view = *render_layer_target(command->source);
		source_view.origin = (SDL_Point){ command->source_origin[0], command->source_origin[1] };
		source = &source_view;
	}
	render_hidden = !(command->flags & RENDER_COMMAND_CLASSIC_VISIBLE);
	render_override_targets(&view, source == &view ? NULL : source);
	replays[command->op](command, &view, source);
	render_override_targets(NULL, NULL);
	render_hidden = false;
}

// Replays a recurrence over the planes of subpixel row `subrow` on the whole target.
static void replay_subrow(const RenderCommand *command, int subrow)
{
	render_subrow_first = subrow;
	render_subrow_count = 1;
	replay_whole(command);
	render_subrow_first = 0;
	render_subrow_count = 2;
}

static void run_task(const Phase *phase, int task)
{
	const RenderCommand *const *commands = frame_plan + phase->first;
	switch (phase->kind)
	{
	case PHASE_BAND:
		for (Uint32 i = 0; i < phase->count; ++i)
			replay_chunk(commands[i], task, false);
		break;
	case PHASE_CROSS: replay_chunk(commands[0], task, true); break;
	case PHASE_SUBROWS: replay_subrow(commands[0], task); break;
	default: replay_full(commands[0]); break;
	}
}

/* The last participant to arrive releases the others. Waiters spin briefly, which covers balanced tasks, then sleep so
 * that idle workers leave their cores to the main and audio threads; the main thread spins longer, as it has nothing
 * else to run and its wake-up delays the frame. */
static void phase_barrier(bool main_thread)
{
	// Read before arriving: once the last participant arrives, the main thread may publish the next frame.
	const int count = frame_participants, generation = atomic_load(&barrier_generation);
	if (atomic_fetch_add(&barrier_arrived, 1) == count - 1)
	{
		atomic_store(&barrier_arrived, 0);
		SDL_LockMutex(barrier_mutex);
		atomic_fetch_add(&barrier_generation, 1);
		SDL_BroadcastCondition(barrier_released);
		SDL_UnlockMutex(barrier_mutex);
		return;
	}
	const unsigned int spins = main_thread ? 1u << 16 : 1u << 10;
	for (unsigned int spin = 0; spin < spins; ++spin)
	{
		if (atomic_load_explicit(&barrier_generation, memory_order_acquire) != generation)
			return;
		SDL_CPUPauseInstruction();
	}
	SDL_LockMutex(barrier_mutex);
	while (atomic_load(&barrier_generation) == generation)
		SDL_WaitCondition(barrier_released, barrier_mutex);
	SDL_UnlockMutex(barrier_mutex);
}

// Every participant pulls tasks and takes every barrier; after the last barrier it reads no shared state.
static void participate(int index)
{
	Phase *const phase = frame_phases;
	const size_t count = frame_phase_count;
	for (size_t p = 0; p < count; ++p)
	{
		for (int task; (task = atomic_fetch_add(&phase[p].next, 1)) < phase[p].tasks; )
			run_task(&phase[p], task);
		phase_barrier(index == 0);
	}
}

static int SDLCALL composition_worker(void *data)
{
	const int index = (int)(intptr_t)data;
	diagnostics_exclude_thread();
	for (;;)
	{
		SDL_WaitSemaphore(wake[index]);
		// Pairs with the release in replay_plan, so the published plan happens before this frame's work.
		(void)atomic_load_explicit(&frames_published, memory_order_acquire);
		participate(index);
	}
	return 0;
}

static int start_workers(int count);

static const char *test_override(const char *variable, const char *property, char *buffer)
{
	const char *value = SDL_getenv(variable);
#ifdef __ANDROID__
	if (!value && __system_property_get(property, buffer) > 0)
		value = buffer;
#endif
	return value && *value ? value : NULL;
}

/* Participants adapt: composition starts on one thread. When the mean over ADAPT_FRAMES presented frames exceeds the
 * budget it tries one more thread, up to one fewer than the logical cores (at most four), which leaves the audio thread
 * room. A try that does not cut the mean by 5% is undone, and the next try waits twice as long as the last (from
 * TRY_WINDOWS windows): scenes that threads do not speed up stay on fewer threads. A thread is released when the mean
 * projected onto one thread fewer stays under 60% of the budget.
 * OPENTYRIAN_BANDS (Android: debug.opentyrian.bands) fixes the count; OPENTYRIAN_BAND_CHUNKS (debug.opentyrian.chunks)
 * sets the row chunks per participant. */
static void composition_init(void)
{
	if (max_participants)
		return;
	char buffer[92];
	max_participants = SDL_clamp(SDL_GetNumLogicalCPUCores() - 1, 1, MAX_PARTICIPANTS);
	const char *value = test_override("OPENTYRIAN_BANDS", "debug.opentyrian.bands", buffer);
	if (value)
	{
		fixed_participants = true;
		max_participants = participants = SDL_clamp(SDL_atoi(value), 1, MAX_PARTICIPANTS);
	}
	barrier_mutex = SDL_CreateMutex();
	barrier_released = SDL_CreateCondition();
	if (!barrier_mutex || !barrier_released)
		max_participants = 1;
	participants = start_workers(MIN(participants, max_participants));
#ifdef OPENTYRIAN_DEV_HARNESS
	// Per-op profiles time single-threaded replay.
	if (dev_harness_profile_ops)
	{
		fixed_participants = true;
		max_participants = participants = 1;
	}
#endif
	value = test_override("OPENTYRIAN_BAND_CHUNKS", "debug.opentyrian.chunks", buffer);
	chunks_per_participant = value ? SDL_clamp(SDL_atoi(value), 1, 16) : DEFAULT_CHUNKS_PER_PARTICIPANT;
#ifdef OPENTYRIAN_DEV_HARNESS
	if ((value = SDL_getenv("OPENTYRIAN_BANDS_BUDGET_MS")) != NULL)
		budget_ms = SDL_atof(value);
#endif
	SDL_Log("Composition: %s %d of up to %d threads, %d row chunks per thread", fixed_participants ? "fixed at" : "adaptive from",
	        participants, max_participants, chunks_per_participant);
}

// Starts workers so that `count` participants can run; returns how many can.
static int start_workers(int count)
{
	while (workers + 1 < count)
	{
		const int index = workers + 1;
		wake[index] = SDL_CreateSemaphore(0);
		SDL_Thread *thread = wake[index] ? SDL_CreateThread(composition_worker, "compose", (void *)(intptr_t)index) : NULL;
		if (!thread)
		{
			SDL_Log("Composition worker: %s; composing on %d threads", SDL_GetError(), index);
			max_participants = index;
			return max_participants;
		}
		SDL_DetachThread(thread);
		workers = index;
	}
	return count;
}

static void set_participants(int next, double mean, const char *why)
{
	next = start_workers(next);
	if (next != participants)
		SDL_Log("Composition threads: %d -> %d (mean %.2f ms over %d frames; %s)", participants, next, mean, ADAPT_FRAMES, why);
	participants = next;
}

static void adapt_participants(void)
{
	window_ns += frame_composition_ns;
	frame_composition_ns = 0;
	if (fixed_participants || ++window_frames < ADAPT_FRAMES)
		return;
	const double mean = window_ns / 1e6 / window_frames;
	window_ns = 0;
	window_frames = 0;
	if (windows_until_try)
		--windows_until_try;
	if (trial_baseline_ms > 0)
	{
		const double baseline = trial_baseline_ms;
		trial_baseline_ms = 0;
		if (mean > 0.95 * baseline)
		{
			windows_until_try = try_wait;
			try_wait = MIN(2 * try_wait, MAX_TRY_WINDOWS);
			set_participants(participants - 1, mean, "no gain");
			return;
		}
		try_wait = TRY_WINDOWS;
	}
	if (mean > budget_ms && participants < max_participants && !windows_until_try)
	{
		trial_baseline_ms = mean;
		set_participants(participants + 1, mean, "over budget");
	}
	else if (participants > 1 && mean * participants / (participants - 1) < 0.6 * budget_ms)
		set_participants(participants - 1, mean, "under budget");
}

int display_list_participants(void)
{
	return participants;
}

static void add_command(const RenderCommand *command)
{
	const RenderTarget *target = render_layer_target(command->layer);
	if (!command_draws(command, target))
		return;
	count_effect(command);
	if (plan_count == plan_capacity)
	{
		plan_capacity = plan_capacity ? plan_capacity * 2 : 1024;
		plan = realloc(plan, plan_capacity * sizeof(*plan));
		if (!plan) abort();
	}
	const PhaseKind kind = phase_kind(command, target);
	if (!(kind == PHASE_BAND && phase_count && phases[phase_count - 1].kind == PHASE_BAND))
	{
		if (phase_count == phase_capacity)
		{
			phase_capacity = phase_capacity ? phase_capacity * 2 : 64;
			phases = realloc(phases, phase_capacity * sizeof(*phases));
			if (!phases) abort();
		}
		phases[phase_count++] = (Phase){ .kind = kind, .first = plan_count };
	}
	++phases[phase_count - 1].count;
	plan[plan_count++] = command;
}

static void replay_plan(void)
{
	frame_participants = participants;
	frame_chunks = participants * chunks_per_participant;
	for (size_t p = 0; p < phase_count; ++p)
	{
		Phase *phase = &phases[p];
		phase->tasks = phase->kind == PHASE_BAND || phase->kind == PHASE_CROSS ? frame_chunks : phase->kind == PHASE_SUBROWS ? 2 : 1;
		atomic_store(&phase->next, 0);
	}
	frame_plan = plan;
	frame_phases = phases;
	frame_phase_count = phase_count;
	atomic_fetch_add_explicit(&frames_published, 1, memory_order_release);
	for (int worker = 1; worker < frame_participants; ++worker)
		SDL_SignalSemaphore(wake[worker]);
	participate(0);
	plan_count = phase_count = 0;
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
	composition_init();
	const Uint64 started = SDL_GetTicksNS();
	const bool banded = participants > 1;
	size_t p = 0, h = 0;
	while (p < field->count || (h < hud.count && (!bounded || !order_before(limit, hud.commands[h].order))))
	{
		const bool take_hud = !(h == hud.count || (bounded && order_before(limit, hud.commands[h].order)) ||
		                        (p < field->count && order_before(field->commands[p].order, hud.commands[h].order)));
		const RenderCommand *command = take_hud ? &hud.commands[h++] : &field->commands[p++];
		if (presented || !(command->flags & RENDER_COMMAND_PRESENT))
		{
			if (banded)
				add_command(command);
			else
				replay_command(command);
		}
	}
	if (banded && plan_count)
		replay_plan();
	frame_composition_ns += SDL_GetTicksNS() - started;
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
	adapt_participants();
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
