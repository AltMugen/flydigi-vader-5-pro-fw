#ifndef MAIN_CYCLE_COUNTER_H
#define MAIN_CYCLE_COUNTER_H

#include <stdint.h>

/* A count that runs on its own, for timing code on the controller. Only an
 * image built with PASS_TIMING=1 uses it, see system/pass_timing.h. */

/* What one count of cycle_counter_read() is. */
typedef enum {
    COUNT_NONE,         /* cycle_counter_init() has not run */
    COUNT_CYCLES,       /* a cycle of the core, CORE_MHZ of them in a microsecond */
    COUNT_MICROSECONDS, /* the chip has no cycle counter: the 1 kHz timer's count */
} CountUnit;

enum { CORE_MHZ = 144 };

/* Starts the core's cycle counter if the chip has one that runs, and says
 * which count cycle_counter_read() returns from now on. The microseconds need
 * timebase_init() first. */
CountUnit cycle_counter_init(void);
/* The count now. It wraps around; a difference of two reads is the time
 * between them. */
uint32_t cycle_counter_read(void);

#endif
