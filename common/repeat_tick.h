#ifndef F5_REPEAT_TICK_H
#define F5_REPEAT_TICK_H

#include "timer.h"
#include "protocol.h"

/* Advance the 10 ms clock even when no motor report is pending. */
static inline int repeat_tick_elapsed(u32 *last)
{
    if (!clock_time_exceed(*last, REPEAT_TICK_MS * 1000))
        return 0;
    *last = clock_time();
    return 1;
}

#endif
