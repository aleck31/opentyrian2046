#ifndef GAMEPLAY_CLOCK_H
#define GAMEPLAY_CLOCK_H

#include "opentyr.h"

typedef struct
{
	Uint64 last_ns, accumulator_ns;
	unsigned int ticks;
	bool immediate;
} StepClock;

void step_clock_reset(StepClock *clock, Uint64 now_ns, bool immediate);
Uint64 step_clock_wait(StepClock *clock, Uint64 now_ns, Uint64 period_ns, bool fast);
void step_clock_take(StepClock *clock, Uint64 period_ns, bool fast);
bool step_clock_present(StepClock *clock, Uint64 now_ns, Uint64 next_period_ns, bool fast);
Uint64 step_clock_finish_burst(StepClock *clock, Uint64 now_ns, Uint64 next_period_ns, bool fast);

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
