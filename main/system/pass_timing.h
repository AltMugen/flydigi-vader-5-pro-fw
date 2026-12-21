#ifndef MAIN_PASS_TIMING_H
#define MAIN_PASS_TIMING_H

#include "driver/cycle_counter.h"
#include "system/state.h"
#include <stdint.h>

/* How long the passes of the main loop take, by the state they ran in, since
 * start-up. Only an image built with PASS_TIMING=1 keeps it: the scheduler
 * times every pass that has a millisecond to work through, and the host reads
 * the result as snapshot group 0x21 (DIAG_CORE, CORE_SNAPSHOT), which a
 * release image does not have.
 *
 * The request's first argument is a RunState; a missing one reads as
 * STATE_NONE. A second argument with bit 0 set clears the passes of every
 * state once they have been read. A state past the last one is refused with
 * DIAGNOSTIC_INVALID. */

typedef struct __attribute__((packed)) {
    uint8_t unit;    /* CountUnit; COUNT_NONE before the scheduler starts */
    uint8_t state;   /* the RunState asked for */
    uint16_t per_us; /* counts in a microsecond */
    uint32_t passes;
    uint32_t mean;  /* in counts, rounded down; 0 without passes */
    uint32_t worst; /* in counts */
    uint32_t late;  /* passes that took a millisecond or longer */
} PassTiming;
_Static_assert(sizeof(PassTiming) == 20, "PassTiming size");

enum { PASS_TIMING_CLEAR = 1 };

/* Begins counting in the unit that the counter has. Clears what was kept. */
void pass_timing_start(CountUnit unit);
/* Adds a pass that took `count` counts in `state`. */
void pass_timing_record(RunState state, uint32_t count);
/* Writes the PassTiming that args ask for. Returns its size, or 0 when the
 * state is out of range or there is no room for it. */
uint8_t pass_timing_report(const uint8_t *args, uint8_t size, uint8_t *out, uint8_t capacity);

#endif
