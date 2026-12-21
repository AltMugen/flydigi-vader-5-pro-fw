#include "driver/timebase.h"
#include "base/clock.h"
#include "driver/irq.h"
#include "driver/tick_timer.h"

enum {
    TICK_PERIOD_US = 1000,
};

static Timebase timebase;

static void timebase_tick(void)
{
    if (timebase.elapsed != UINT16_MAX)
        ++timebase.elapsed;
    ++timebase.phase;
    ++timebase.ticks;

    if (timebase.phase % 10 == 0)
        timebase.due[TIMEBASE_10MS] = true;
    if (timebase.phase % 5 == 0)
        timebase.due[TIMEBASE_5MS] = true;
    if (timebase.phase >= 1000) {
        timebase.due[TIMEBASE_SECOND] = true;
        timebase.phase = 0;
    }
}

void timebase_init(void)
{
    tick_timer_init(TICK_TIMER_6);
    tick_timer_start(TICK_TIMER_6, TICK_PERIOD_US, timebase_tick);
}

uint32_t ticks(void)
{
    return timebase.ticks;
}

uint16_t timebase_take_elapsed(void)
{
    /* A millisecond that ended between the two would be cleared uncounted. */
    uint32_t mask = irq_mask();
    uint16_t elapsed = timebase.elapsed;
    timebase.elapsed = 0;
    irq_unmask(mask);
    return elapsed;
}

bool timebase_take(TimebaseFlag flag)
{
    /* A flag that is down is left alone: the interrupt may be raising it. */
    if (!timebase.due[flag])
        return false;
    timebase.due[flag] = false;
    return true;
}

uint32_t timebase_microseconds(void)
{
    uint32_t ms;
    uint16_t count;
    bool pending;
    do {
        ms = timebase.ticks;
        count = tick_timer_count(TICK_TIMER_6, &pending);
    } while (timebase.ticks != ms);
    /* The counter has begun a period that the interrupt has not counted yet. */
    if (pending && count < TICK_PERIOD_US / 2)
        ++ms;
    return ms * TICK_PERIOD_US + count;
}
