#include <string.h>
#include "driver.h"
#include "receiver.h"
#include "scheduler.h"

u8 reserved_after_session[40];
u32 slot;

_attribute_ram_code_sec_ void timer_tick(void)
{
    tick_link();
    tick_input();
    if (!pairing) {
        if (hold_ticks)
            --hold_ticks;
        if (connected) {
            tick_connected();
            if (timer_period == 500)
                ++fast_ticks;
            else
                ++slow_ticks;
            timed_out = 1;
        }
        tick_timeout();
    }
}

void restart_timer(u8 fast)
{
    /* Both frame types restart timer 0 at the same offset. */
    if (!fast) {
        timer_period = 380;
        ++normal_frames;
    } else {
        timer_period = 380;
        ++fast_frames;
    }
    timer_stop(TIMER0);
    timer0_set_mode(TIMER_MODE_SYSCLK, TIMER_COUNTS_PER_MS - timer_period * TIMER_COUNTS_PER_US,
                    TIMER_COUNTS_PER_MS);
    timer_start(TIMER0);
}
