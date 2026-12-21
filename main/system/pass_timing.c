#include "system/pass_timing.h"
#include <stdbool.h>
#include <string.h>

enum { US_PER_PASS = 1000 };

typedef struct {
    uint32_t passes, worst, late;
    uint64_t total;
} StateTiming;

static struct {
    CountUnit unit;
    uint16_t per_us;
    StateTiming states[STATE_COUNT];
} timing;

void pass_timing_start(CountUnit unit)
{
    memset(&timing, 0, sizeof timing);
    timing.unit = unit;
    timing.per_us = unit == COUNT_CYCLES ? CORE_MHZ : 1;
}

void pass_timing_record(RunState state, uint32_t count)
{
    if ((unsigned)state >= STATE_COUNT)
        return;
    StateTiming *s = &timing.states[state];
    ++s->passes;
    s->total += count;
    if (count > s->worst)
        s->worst = count;
    if (count >= (uint32_t)timing.per_us * US_PER_PASS)
        ++s->late;
}

uint8_t pass_timing_report(const uint8_t *args, uint8_t size, uint8_t *out, uint8_t capacity)
{
    uint8_t state = size > 0 ? args[0] : STATE_NONE;
    bool clear = size > 1 && (args[1] & PASS_TIMING_CLEAR);
    if (state >= STATE_COUNT || capacity < sizeof(PassTiming))
        return 0;

    const StateTiming *s = &timing.states[state];
    PassTiming report = {
        .unit = timing.unit,
        .state = state,
        .per_us = timing.per_us,
        .passes = s->passes,
        .mean = s->passes ? (uint32_t)(s->total / s->passes) : 0,
        .worst = s->worst,
        .late = s->late,
    };
    memcpy(out, &report, sizeof report);
    if (clear)
        memset(timing.states, 0, sizeof timing.states);
    return sizeof report;
}
