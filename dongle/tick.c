#include "driver.h"
#include "receiver.h"
#include "scheduler.h"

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
