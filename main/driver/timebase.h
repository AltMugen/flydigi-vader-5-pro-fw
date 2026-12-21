#ifndef MAIN_TIMEBASE_H
#define MAIN_TIMEBASE_H

#include <stdbool.h>
#include <stdint.h>

/* The flags that the 1 kHz interrupt raises at a fixed rate. */
typedef enum { TIMEBASE_5MS, TIMEBASE_10MS, TIMEBASE_SECOND, TIMEBASE_FLAGS } TimebaseFlag;

/* What timebase.c keeps. It is declared here for the tests; nothing else reads
 * it. The main loop clears what the interrupt sets, so those fields are
 * volatile. */
typedef struct {
    /* What ticks() returns. Only the interrupt writes it. */
    volatile uint32_t ticks;
    /* Milliseconds since timebase_take_elapsed() last took them. Stops at the
     * largest value instead of wrapping. */
    volatile uint16_t elapsed;
    /* By TimebaseFlag: its period has passed since timebase_take() last took
     * it. */
    volatile bool due[TIMEBASE_FLAGS];
    /* Milliseconds into the current second. The interrupt's own. */
    uint16_t phase;
} Timebase;

/* Starts the 1 kHz interrupt, which ticks() of base/clock.h needs as well. */
void timebase_init(void);
/* The milliseconds since the last call, and starts counting again from 0. One
 * that ends between the read and the clear is not counted. */
uint16_t timebase_take_elapsed(void);
/* Whether the flag was raised since the last call for it, and lowers it. */
bool timebase_take(TimebaseFlag flag);
/* Microseconds since the 1 kHz interrupt started, wrapping around. For
 * timing code; see driver/cycle_counter.h. */
uint32_t timebase_microseconds(void);

#endif
