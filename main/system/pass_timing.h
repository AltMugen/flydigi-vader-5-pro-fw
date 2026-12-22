#ifndef MAIN_PASS_TIMING_H
#define MAIN_PASS_TIMING_H

#include "driver/cycle_counter.h"
#include "system/modes.h"
#include <stdint.h>

/* How long the passes of the main loop take, by the state they ran in and by
 * the steps they consist of, since start-up. Only an image built with
 * PASS_TIMING=1 keeps it: the scheduler times every pass that has a millisecond
 * to work through, and the host reads the result as snapshot group 0x21
 * (DIAG_CORE, CORE_SNAPSHOT), which a release image does not have.
 *
 * The request's first argument is a RunState; a missing one reads as
 * STATE_NONE. A second argument with bit 0 set clears the passes of every
 * state once they have been read, and the pass that does it is left out. The
 * third is a PassStep: STEP_WHOLE, or none, is answered with a PassTiming and
 * any other with a StepTiming. A state or a step past the last one is refused
 * with DIAGNOSTIC_INVALID. The first images with PASS_TIMING ignore the third
 * argument and always answer a PassTiming, so the host tells them by the
 * length of the answer. */

/* What a pass spends its time on. The steps of a pass add up to the whole. */
typedef enum {
    STEP_WHOLE,   /* the pass from beginning to end */
    STEP_BOARD,   /* the exchange with the display board */
    STEP_SENSORS, /* reading the motion sensor, the axes and the switches */
    STEP_INPUT,   /* filters, calibration, activity and shortcuts */
    STEP_MAPPING,
    STEP_HAPTICS,
    STEP_REPORTS, /* host commands, reports and the transport */
    STEP_DOCK,
    STEP_LIGHTS, /* what the display and the lights show */
    STEP_OTHER,  /* the state, settings, power, the service sequence, the factory test */
    STEP_COUNT
} PassStep;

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

/* Begins as a PassTiming does. A step that a pass does not have, or has twice,
 * counts in it once, with 0 or with the sum. */
typedef struct __attribute__((packed)) {
    uint8_t unit, state;
    uint16_t per_us;
    uint32_t passes;
    uint32_t mean, worst; /* of the step */
    uint8_t step;         /* the PassStep asked for */
    uint8_t steps;        /* STEP_COUNT of this image */
} StepTiming;
_Static_assert(sizeof(StepTiming) == 18, "StepTiming size");

enum { PASS_TIMING_CLEAR = 1 };

/* Begins counting in the unit that the counter has. Clears what was kept. */
void pass_timing_start(CountUnit unit);
/* Adds a pass in `state` whose steps took spent[step] counts. The whole pass is
 * their sum; spent[STEP_WHOLE] is not read. */
void pass_timing_record(RunState state, const uint32_t spent[STEP_COUNT]);
/* Writes the PassTiming or the StepTiming that args ask for. Returns its size,
 * or 0 when the state or the step is out of range or there is no room for it. */
uint8_t pass_timing_report(const uint8_t *args, uint8_t size, uint8_t *out, uint8_t capacity);

#endif
