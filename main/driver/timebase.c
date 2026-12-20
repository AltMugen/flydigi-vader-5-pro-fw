#include "driver/timebase.h"
#include "driver/delay.h"
#include "driver/tick_timer.h"

enum {
    TICK_PERIOD_US = 1000,
};

Timebase timebase;

static void timebase_tick(void)
{
    static uint16_t phase;
    if (timebase.elapsed != UINT16_MAX)
        ++timebase.elapsed;
    ++phase;
    tick_isr();

    if (phase % 10 == 0)
        timebase.ms10 = 1;
    if (phase % 5 == 0)
        timebase.ms5 = 1;
    if (phase % 500 == 0)
        timebase.ms500 = 1;
    if (phase >= 1000) {
        timebase.second = 1;
        phase = 0;
    }
}

void timebase_init(void)
{
    tick_timer_init(TICK_TIMER_6);
    tick_timer_start(TICK_TIMER_6, TICK_PERIOD_US, timebase_tick);
}
