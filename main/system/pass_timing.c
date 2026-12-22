#include "system/pass_timing.h"
#include <stdbool.h>
#include <string.h>

enum { US_PER_PASS = 1000 };

typedef struct {
    uint64_t total;
    uint32_t worst;
} StepCost;

typedef struct {
    uint32_t passes, late;
    StepCost steps[STEP_COUNT]; /* by PassStep, the whole pass included */
} StateTiming;

static struct {
    CountUnit unit;
    uint16_t per_us;
    StateTiming states[STATE_COUNT];
    /* The host cleared the passes, in one that is not recorded yet. */
    bool cleared;
} timing;

void pass_timing_start(CountUnit unit)
{
    memset(&timing, 0, sizeof timing);
    timing.unit = unit;
    timing.per_us = unit == COUNT_CYCLES ? CORE_MHZ : 1;
}

static void add(StepCost *cost, uint32_t count)
{
    cost->total += count;
    if (count > cost->worst)
        cost->worst = count;
}

void pass_timing_record(RunState state, const uint32_t spent[STEP_COUNT])
{
    /* Clearing takes a while itself, which would show as the worst pass. */
    bool cleared = timing.cleared;
    timing.cleared = false;
    if ((unsigned)state >= STATE_COUNT || cleared)
        return;

    StateTiming *s = &timing.states[state];
    uint32_t whole = 0;
    for (int step = STEP_WHOLE + 1; step < STEP_COUNT; ++step) {
        add(&s->steps[step], spent[step]);
        whole += spent[step];
    }
    add(&s->steps[STEP_WHOLE], whole);
    ++s->passes;
    if (whole >= (uint32_t)timing.per_us * US_PER_PASS)
        ++s->late;
}

static uint32_t mean(const StateTiming *s, uint8_t step)
{
    return s->passes ? (uint32_t)(s->steps[step].total / s->passes) : 0;
}

static uint8_t report_pass(uint8_t state, uint8_t *out)
{
    const StateTiming *s = &timing.states[state];
    PassTiming report = {
        .unit = timing.unit,
        .state = state,
        .per_us = timing.per_us,
        .passes = s->passes,
        .mean = mean(s, STEP_WHOLE),
        .worst = s->steps[STEP_WHOLE].worst,
        .late = s->late,
    };
    memcpy(out, &report, sizeof report);
    return sizeof report;
}

static uint8_t report_step(uint8_t state, uint8_t step, uint8_t *out)
{
    const StateTiming *s = &timing.states[state];
    StepTiming report = {
        .unit = timing.unit,
        .state = state,
        .per_us = timing.per_us,
        .passes = s->passes,
        .mean = mean(s, step),
        .worst = s->steps[step].worst,
        .step = step,
        .steps = STEP_COUNT,
    };
    memcpy(out, &report, sizeof report);
    return sizeof report;
}

uint8_t pass_timing_report(const uint8_t *args, uint8_t size, uint8_t *out, uint8_t capacity)
{
    uint8_t state = size > 0 ? args[0] : STATE_NONE;
    bool clear = size > 1 && (args[1] & PASS_TIMING_CLEAR);
    uint8_t step = size > 2 ? args[2] : STEP_WHOLE;
    if (state >= STATE_COUNT || step >= STEP_COUNT || capacity < sizeof(PassTiming))
        return 0;

    uint8_t written = step == STEP_WHOLE ? report_pass(state, out) : report_step(state, step, out);
    if (clear) {
        memset(timing.states, 0, sizeof timing.states);
        timing.cleared = true;
    }
    return written;
}
