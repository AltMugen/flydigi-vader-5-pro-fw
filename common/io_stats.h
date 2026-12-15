#ifndef F5_IO_STATS_H
#define F5_IO_STATS_H
#include "platform.h"

/* Both one-second windows start their reset with these seven halfwords.
 * Only the clear operations are visible. The names are provisional. */
extern u16 usb_counter, window_events, input_stats[4];
extern u16 stats_slot_06;

static inline void reset_io_stats(void)
{
    usb_counter = 0;
    window_events = 0;
    for (int i = 0; i < 4; ++i)
        input_stats[i] = 0;
    stats_slot_06 = 0;
}

#endif
