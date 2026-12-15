#include "driver.h"
#include "receiver.h"
#include "scheduler.h"
#include "reports.h"

LinkPhase link_phase = LINK_STARTUP;
u8 confirmations = 0;
u16 busy_count = 0;
u32 last_tick = 0;
u16 fast_frame_total = 0;

_attribute_ram_code_sec_ void timer_tick(void)
{
    tick_link();
    tick_input();
    if (!pairing) {
        if (hold_ticks)
            --hold_ticks;
        if (link_established) {
            tick_connected();
            if (timer_period == 500)
                ++fast_slot_count;
            else
                ++slow_ticks;
            link_tick_ready = 1;
        }
        tick_timeout();
    }
}
