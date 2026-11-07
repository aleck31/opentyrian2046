#ifndef GAMEPLAY_CLOCK_H
#define GAMEPLAY_CLOCK_H

#include "opentyr.h"

typedef struct
{
	Uint64 last_ns, accumulator_ns;
	unsigned int ticks;
	bool immediate;
	// Set by a dropped burst until a burst ends before its cap.
	bool overloaded;
} StepClock;

// Bursts run at most four ticks, or two while every tick composes anyway (pending history) or after a drop.
unsigned int step_clock_cap(const StepClock *clock, bool history);

void step_clock_reset(StepClock *clock, Uint64 now_ns, bool immediate);
Uint64 step_clock_wait(StepClock *clock, Uint64 now_ns, Uint64 period_ns, bool fast);
void step_clock_take(StepClock *clock, Uint64 period_ns, bool fast);
bool step_clock_present(StepClock *clock, Uint64 now_ns, Uint64 next_period_ns, bool fast, unsigned int cap);
Uint64 step_clock_finish_burst(StepClock *clock, Uint64 now_ns, Uint64 next_period_ns, bool fast, unsigned int cap);

void gameplay_clock_start(void);
void gameplay_clock_stop(void);
void gameplay_clock_reset(void);
void gameplay_clock_background(bool background);
bool gameplay_clock_running(void);
void gameplay_clock_tick_begin(void);
bool gameplay_clock_present(bool force);
void gameplay_clock_tick_end(bool force);

#ifdef OPENTYRIAN_DEV_HARNESS
void gameplay_clock_fixture(void);
#endif

#endif
