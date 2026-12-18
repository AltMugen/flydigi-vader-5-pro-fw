#include "timebase.h"
#include "timers.h"
#include "driver/delay.h"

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
    TimerConfig config;
    timer_init(2);
    config.id = 2;
    config.period = 1000;
    config.callback = timebase_tick;
    timer_start(&config);
}
