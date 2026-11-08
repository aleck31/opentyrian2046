#ifndef DIAGNOSTICS_H
#define DIAGNOSTICS_H

#include "opentyr.h"

enum { DIAG_COMPOSITION, DIAG_UPLOAD, DIAG_PRESENT, DIAG_WAIT, DIAG_PHASES };
typedef struct { Uint64 start; int phase; bool outer; } DiagnosticScope;
extern bool diagnostics_enabled;
DiagnosticScope diagnostics_begin(int phase);
void diagnostics_end(DiagnosticScope *scope);
void diagnostics_tick_begin(void);
void diagnostics_tick_end(void);
void diagnostics_frame_end(void);
void diagnostics_report(void);
void diagnostics_loop(unsigned int ticks, Uint64 dropped_ns);
void diagnostics_clock_reset(void);
// Scopes on the calling thread record nothing.
void diagnostics_exclude_thread(void);
#define DIAGNOSTIC_SCOPE(phase) DiagnosticScope diagnostic_scope __attribute__((cleanup(diagnostics_end))) = diagnostics_begin(phase)

#endif
