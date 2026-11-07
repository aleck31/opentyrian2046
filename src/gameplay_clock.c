#include "gameplay_clock.h"

#include "dev_harness.h"
#include "diagnostics.h"
#include "keyboard.h"
#include "nortsong.h"
#include "varz.h"
#include "display_list.h"

#include <assert.h>
#include <stdlib.h>

enum { MAX_BURST_TICKS = 4, LOADED_BURST_TICKS = 2 };

static void step_clock_update(StepClock *clock, Uint64 now_ns, bool fast)
{
	assert(now_ns >= clock->last_ns);
	if (fast)
		clock->accumulator_ns = 0;
	else
		clock->accumulator_ns += now_ns - clock->last_ns;
	clock->last_ns = now_ns;
}

void step_clock_reset(StepClock *clock, Uint64 now_ns, bool immediate)
{
	*clock = (StepClock){ .last_ns = now_ns, .immediate = immediate };
}

Uint64 step_clock_wait(StepClock *clock, Uint64 now_ns, Uint64 period_ns, bool fast)
{
	assert(period_ns);
	step_clock_update(clock, now_ns, fast);
	return fast || clock->immediate || clock->accumulator_ns >= period_ns ? 0 : period_ns - clock->accumulator_ns;
}

void step_clock_take(StepClock *clock, Uint64 period_ns, bool fast)
{
	assert(clock->ticks < MAX_BURST_TICKS);
	if (!fast && !clock->immediate)
	{
		assert(clock->accumulator_ns >= period_ns);
		clock->accumulator_ns -= period_ns;
	}
	clock->immediate = false;
	++clock->ticks;
}

unsigned int step_clock_cap(const StepClock *clock, bool history)
{
	// Skipping a presentation saves only upload and present when history replays every tick.
	return history || clock->overloaded ? LOADED_BURST_TICKS : MAX_BURST_TICKS;
}

bool step_clock_present(StepClock *clock, Uint64 now_ns, Uint64 next_period_ns, bool fast, unsigned int cap)
{
	Uint64 wait = step_clock_wait(clock, now_ns, next_period_ns, fast);
	return fast || clock->ticks >= cap || wait > 0;
}

Uint64 step_clock_finish_burst(StepClock *clock, Uint64 now_ns, Uint64 next_period_ns, bool fast, unsigned int cap)
{
	step_clock_update(clock, now_ns, fast);
	Uint64 dropped = 0;
	// Substep time remains available; a capped burst drops the debt beyond one period, which runs the next tick at once.
	if (!fast && clock->ticks >= cap && clock->accumulator_ns >= next_period_ns)
	{
		dropped = clock->accumulator_ns - next_period_ns;
		clock->accumulator_ns = next_period_ns;
		clock->overloaded = true;
	}
	else
		clock->overloaded = false;
	clock->ticks = 0;
	return dropped;
}

static StepClock gameplay;
static bool running, in_tick, burst_end, reset_burst, backgrounded;
static unsigned int burst_cap = MAX_BURST_TICKS;
static SDL_AtomicInt lifecycle_background, lifecycle_generation;
static int lifecycle_seen;
static bool lifecycle_watch_installed;

void gameplay_clock_background(bool background)
{
	SDL_SetAtomicInt(&lifecycle_background, background);
	SDL_AddAtomicInt(&lifecycle_generation, 1);
}

static bool SDLCALL watch_lifecycle(void *userdata, SDL_Event *event)
{
	switch (event->type)
	{
	case SDL_EVENT_WILL_ENTER_BACKGROUND:
	case SDL_EVENT_DID_ENTER_BACKGROUND:
		gameplay_clock_background(true);
		break;
	case SDL_EVENT_WILL_ENTER_FOREGROUND:
		SDL_AddAtomicInt(&lifecycle_generation, 1);
		break;
	case SDL_EVENT_DID_ENTER_FOREGROUND:
		gameplay_clock_background(false);
		break;
	}
	return true;
}

static void sync_lifecycle(void)
{
	int generation = SDL_GetAtomicInt(&lifecycle_generation);
	if (generation != lifecycle_seen)
	{
		lifecycle_seen = generation;
		backgrounded = SDL_GetAtomicInt(&lifecycle_background) != 0;
		gameplay_clock_reset();
	}
}

static bool fast_clock(void)
{
#ifdef OPENTYRIAN_DEV_HARNESS
	return dev_harness_fast();
#else
	return false;
#endif
}

static Uint64 next_period(void)
{
	unsigned int frames = frameCountMax;
	if (pentiumMode)
		frames = frames == 2 ? 3 : 2;
	return nortsong_gameplay_period_ns(frames);
}

void gameplay_clock_start(void)
{
	if (!lifecycle_watch_installed)
	{
		if (!SDL_AddEventWatch(watch_lifecycle, NULL)) abort();
		lifecycle_watch_installed = true;
	}
	lifecycle_seen = SDL_GetAtomicInt(&lifecycle_generation);
	backgrounded = SDL_GetAtomicInt(&lifecycle_background) != 0;
	step_clock_reset(&gameplay, SDL_GetTicksNS(), true);
	running = true;
	in_tick = burst_end = reset_burst = false;
	diagnostics_clock_reset();
}

void gameplay_clock_stop(void)
{
	running = in_tick = burst_end = reset_burst = false;
	step_clock_reset(&gameplay, SDL_GetTicksNS(), false);
	diagnostics_clock_reset();
}

bool gameplay_clock_running(void)
{
	return running;
}

void gameplay_clock_reset(void)
{
	if (!running) return;
	step_clock_reset(&gameplay, SDL_GetTicksNS(), false);
	if (in_tick) gameplay.ticks = 1;
	reset_burst = in_tick;
	diagnostics_clock_reset();
}

void gameplay_clock_tick_begin(void)
{
	assert(running && !in_tick);
	for (;;)
	{
		sync_lifecycle();
		if (backgrounded)
		{
			service_SDL_events(false);
			sync_lifecycle();
			if (backgrounded)
			{
				DIAGNOSTIC_SCOPE(DIAG_WAIT);
				SDL_Delay(16);
				continue;
			}
		}
		Uint64 period = next_period();
		Uint64 wait = step_clock_wait(&gameplay, SDL_GetTicksNS(), period, fast_clock());
		if (wait)
		{
			DIAGNOSTIC_SCOPE(DIAG_WAIT);
			SDL_DelayNS(wait);
			continue;
		}
		step_clock_take(&gameplay, period, fast_clock());
#ifdef OPENTYRIAN_DEV_HARNESS
		if (fast_clock()) dev_harness_advance_step(period);
#endif
		break;
	}
	in_tick = true;
	burst_end = false;
}

bool gameplay_clock_present(bool force)
{
	if (!running) return true;
	assert(in_tick);
	sync_lifecycle();
	burst_cap = step_clock_cap(&gameplay, display_list_history_pending());
	burst_end = force || reset_burst || step_clock_present(&gameplay, SDL_GetTicksNS(), next_period(), fast_clock(), burst_cap);
	return burst_end;
}

void gameplay_clock_tick_end(bool force)
{
	if (!running) return;
	assert(in_tick);
	sync_lifecycle();
	in_tick = false;
	if (burst_end || force || reset_burst)
	{
		unsigned int ticks = gameplay.ticks;
		Uint64 dropped = step_clock_finish_burst(&gameplay, SDL_GetTicksNS(), next_period(), fast_clock(), burst_cap);
		diagnostics_loop(ticks, dropped);
		reset_burst = false;
	}
}

#ifdef OPENTYRIAN_DEV_HARNESS
#include <stdio.h>

static void require(bool condition)
{
	if (!condition) abort();
}

void gameplay_clock_fixture(void)
{
	StepClock clock;
	const Uint64 period = 28750023;
	const unsigned int cap = MAX_BURST_TICKS;
	step_clock_reset(&clock, 0, true);
	require(step_clock_wait(&clock, 0, period, false) == 0);
	step_clock_take(&clock, period, false);
	require(step_clock_present(&clock, 0, period, false, cap));
	require(step_clock_finish_burst(&clock, 0, period, false, cap) == 0);
	require(step_clock_wait(&clock, 10, period, false) == period - 10);
	require(step_clock_wait(&clock, period - 1, period, false) == 1);
	require(step_clock_wait(&clock, period, period, false) == 0);
	step_clock_take(&clock, period, false);
	require(step_clock_present(&clock, period, period, false, cap));
	require(step_clock_finish_burst(&clock, period, period, false, cap) == 0);

	Uint64 hitch = 11 * period + period / 2;
	require(step_clock_cap(&clock, false) == MAX_BURST_TICKS && step_clock_cap(&clock, true) == LOADED_BURST_TICKS);
	for (unsigned int i = 0; i < MAX_BURST_TICKS; ++i)
	{
		require(step_clock_wait(&clock, hitch, period, false) == 0);
		step_clock_take(&clock, period, false);
		require(step_clock_present(&clock, hitch, period, false, cap) == (i == MAX_BURST_TICKS - 1));
	}
	// A drop keeps one period of credit and caps the following bursts at two ticks until one ends early.
	require(step_clock_finish_burst(&clock, hitch, period, false, cap) == 5 * period + period / 2);
	require(clock.overloaded && step_clock_cap(&clock, false) == LOADED_BURST_TICKS);
	require(step_clock_wait(&clock, hitch, period, false) == 0);
	step_clock_take(&clock, period, false);
	require(step_clock_present(&clock, hitch, period, false, LOADED_BURST_TICKS));
	require(step_clock_finish_burst(&clock, hitch, period, false, LOADED_BURST_TICKS) == 0 && !clock.overloaded);
	step_clock_reset(&clock, hitch + 10000000000ULL, false);
	require(step_clock_wait(&clock, hitch + 10000000000ULL, period, false) == period);

	step_clock_reset(&clock, 0, false);
	Uint64 slow = nortsong_gameplay_period_ns(3), normal = nortsong_gameplay_period_ns(2);
	require(step_clock_wait(&clock, slow, slow, false) == 0);
	step_clock_take(&clock, slow, false);
	require(step_clock_finish_burst(&clock, slow, normal, false, cap) == 0);
	require(step_clock_wait(&clock, slow + normal - 1, normal, false) == 1);
	require(step_clock_wait(&clock, slow + normal, normal, false) == 0);
	step_clock_take(&clock, normal, false);
	require(step_clock_finish_burst(&clock, slow + normal, slow, false, cap) == 0);

	step_clock_reset(&clock, 0, false);
	for (unsigned int i = 0; i < 10; ++i)
	{
		require(step_clock_wait(&clock, i, period, true) == 0);
		step_clock_take(&clock, period, true);
		require(step_clock_present(&clock, i, period, true, cap));
		require(step_clock_finish_burst(&clock, i, period, true, cap) == 0);
	}
	puts("Gameplay clock: immediate start, fractional waits, four-tick cap, drop with one period of credit, two-tick cap under load, reset, variable periods and FAST pass");
}
#endif
