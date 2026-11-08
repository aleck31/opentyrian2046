#include "diagnostics.h"
#include "display_list.h"
#ifdef OPENTYRIAN_DEV_HARNESS
#include "dev_harness.h"
#endif

#include <stdlib.h>
#include <string.h>

bool diagnostics_enabled;
// Composition workers run inside the main thread's composition scope, which measures them.
static _Thread_local bool excluded_thread;
static unsigned int depth[DIAG_PHASES], samples, cursor;
static Uint64 totals[DIAG_PHASES], tick_start, window_start;
static double values[4][256], sums[4], maxima[4];
static bool in_tick;
static Uint64 cadence_start, cadence_ticks, bursts, catchups, dropped_debt_ns;
static unsigned int max_burst;

void diagnostics_exclude_thread(void)
{
	excluded_thread = true;
}

DiagnosticScope diagnostics_begin(int phase)
{
	if (!diagnostics_enabled || excluded_thread)
		return (DiagnosticScope){0};
	bool outer = depth[phase]++ == 0;
	return (DiagnosticScope){ outer ? SDL_GetPerformanceCounter() : 0, phase, outer };
}

void diagnostics_end(DiagnosticScope *scope)
{
	if (!diagnostics_enabled || excluded_thread)
		return;
	if (scope->outer)
		totals[scope->phase] += SDL_GetPerformanceCounter() - scope->start;
	--depth[scope->phase];
}

static int compare(const void *a, const void *b)
{
	double x = *(const double *)a, y = *(const double *)b;
	return (x > y) - (x < y);
}

void diagnostics_report(void)
{
	if (!diagnostics_enabled || !samples)
		return;
	const char *names[] = { "simulation", "composition", "conversion/upload", "present" };
	unsigned int n = MIN(samples, 256);
	for (int phase = 0; phase < 4; ++phase)
	{
		double sorted[256];
		memcpy(sorted, values[phase], n * sizeof(double));
		qsort(sorted, n, sizeof(double), compare);
		SDL_Log("timing %s: mean %.3f ms p95 %.3f ms max %.3f ms (%u samples; p95 last %u)",
		        names[phase], sums[phase] / samples, sorted[(95 * n + 99) / 100 - 1], maxima[phase], samples, n);
	}
	SDL_Log("timing composition threads: %d", display_list_participants());
	if (cadence_start && cadence_ticks)
	{
		double seconds = (double)(SDL_GetPerformanceCounter() - cadence_start) / SDL_GetPerformanceFrequency();
		SDL_Log("timing cadence: %.3f ticks/s (%llu ticks, %llu bursts, %llu catch-up ticks, max %u, dropped %.3f ms)",
		        cadence_ticks / seconds, (unsigned long long)cadence_ticks, (unsigned long long)bursts,
		        (unsigned long long)catchups, max_burst, dropped_debt_ns / 1000000.0);
	}
	diagnostics_clock_reset();
	samples = cursor = 0;
	memset(sums, 0, sizeof(sums));
	memset(maxima, 0, sizeof(maxima));
	window_start = SDL_GetPerformanceCounter();
}

static void sample(Uint64 elapsed)
{
	double ms = 1000.0 / SDL_GetPerformanceFrequency();
	Uint64 excluded = 0;
	for (int phase = 0; phase < DIAG_PHASES; ++phase)
		excluded += totals[phase];
	double current[4] = {
		in_tick && elapsed > excluded ? (elapsed - excluded) * ms : 0,
		totals[DIAG_COMPOSITION] * ms, totals[DIAG_UPLOAD] * ms, totals[DIAG_PRESENT] * ms
	};
#ifdef OPENTYRIAN_DEV_HARNESS
	if (in_tick) dev_harness_profile_tick(current);
#endif
	for (int phase = 0; phase < 4; ++phase)
	{
		values[phase][cursor] = current[phase];
		sums[phase] += current[phase];
		maxima[phase] = MAX(maxima[phase], current[phase]);
	}
	cursor = (cursor + 1) % 256;
	++samples;
	memset(totals, 0, sizeof(totals));
	Uint64 now = SDL_GetPerformanceCounter();
	if (!window_start)
		window_start = now;
	if (!in_tick && now - window_start >= 5 * SDL_GetPerformanceFrequency())
		diagnostics_report();
}

void diagnostics_tick_begin(void)
{
	if (diagnostics_enabled)
	{
		memset(totals, 0, sizeof(totals));
		in_tick = true;
		tick_start = SDL_GetPerformanceCounter();
	}
}

void diagnostics_tick_end(void)
{
	if (diagnostics_enabled && in_tick)
	{
		++cadence_ticks;
		sample(SDL_GetPerformanceCounter() - tick_start);
		in_tick = false;
	}
}

void diagnostics_loop(unsigned int ticks, Uint64 dropped_ns)
{
	if (!diagnostics_enabled) return;
	++bursts;
	catchups += ticks > 0 ? ticks - 1 : 0;
	max_burst = MAX(max_burst, ticks);
	dropped_debt_ns += dropped_ns;
	if (window_start && SDL_GetPerformanceCounter() - window_start >= 5 * SDL_GetPerformanceFrequency())
		diagnostics_report();
#ifdef OPENTYRIAN_DEV_HARNESS
	dev_harness_profile_burst(ticks, dropped_ns);
#endif
}

void diagnostics_clock_reset(void)
{
	if (!diagnostics_enabled) return;
	cadence_start = SDL_GetPerformanceCounter();
	cadence_ticks = bursts = catchups = dropped_debt_ns = 0;
	max_burst = 0;
}

void diagnostics_frame_end(void)
{
	if (diagnostics_enabled && !in_tick)
		sample(0);
}
