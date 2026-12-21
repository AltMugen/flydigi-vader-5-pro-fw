/* The timing of the main loop's passes: the mean, the worst case and the late
 * passes by state, the units, the request's arguments and clearing. */
#include "system/pass_timing.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { GUARD = 0x5a };

/* Reads the report through the request bytes, as the host sends them. */
static PassTiming report(const uint8_t *args, uint8_t size)
{
    uint8_t out[sizeof(PassTiming) + 1];
    memset(out, GUARD, sizeof out);
    assert(pass_timing_report(args, size, out, sizeof(PassTiming)) == sizeof(PassTiming));
    assert(out[sizeof(PassTiming)] == GUARD);
    PassTiming result;
    memcpy(&result, out, sizeof result);
    return result;
}

static PassTiming read_state(uint8_t state)
{
    return report(&state, 1);
}

static void check_units(void)
{
    pass_timing_start(COUNT_NONE);
    PassTiming none = read_state(STATE_RUN);
    assert(none.unit == COUNT_NONE && none.per_us == 1 && !none.passes && !none.mean);

    pass_timing_start(COUNT_MICROSECONDS);
    pass_timing_record(STATE_RUN, 999);
    pass_timing_record(STATE_RUN, 1000);
    PassTiming us = read_state(STATE_RUN);
    assert(us.unit == COUNT_MICROSECONDS && us.per_us == 1 && us.late == 1);

    pass_timing_start(COUNT_CYCLES);
    PassTiming cleared = read_state(STATE_RUN);
    assert(cleared.unit == COUNT_CYCLES && cleared.per_us == 144 && !cleared.passes);
    pass_timing_record(STATE_RUN, 143999);
    pass_timing_record(STATE_RUN, 144000);
    assert(read_state(STATE_RUN).late == 1);
}

static void check_statistics(void)
{
    pass_timing_start(COUNT_CYCLES);
    /* A total past 32 bits keeps its mean. */
    for (int i = 0; i < 3; ++i)
        pass_timing_record(STATE_COMPANION, 0xfffffff0u);
    pass_timing_record(STATE_COMPANION, 3);
    PassTiming c = read_state(STATE_COMPANION);
    assert(c.state == STATE_COMPANION && c.passes == 4);
    assert(c.mean == (uint32_t)((3ull * 0xfffffff0u + 3) / 4));
    assert(c.worst == 0xfffffff0u && c.late == 3);

    pass_timing_record(STATE_RUN_WIRELESS, 10);
    pass_timing_record(STATE_RUN_WIRELESS, 21);
    PassTiming w = read_state(STATE_RUN_WIRELESS);
    assert(w.passes == 2 && w.mean == 15 && w.worst == 21 && !w.late);
    assert(read_state(STATE_COMPANION).passes == 4);

    /* Out of range is not kept anywhere. */
    pass_timing_record(STATE_COUNT, 5);
    pass_timing_record((RunState)255, 5);
    for (uint8_t state = 0; state < STATE_COUNT; ++state)
        if (state != STATE_COMPANION && state != STATE_RUN_WIRELESS)
            assert(!read_state(state).passes);
}

static void check_arguments(void)
{
    pass_timing_start(COUNT_CYCLES);
    pass_timing_record(STATE_NONE, 7);
    pass_timing_record(STATE_RUN, 8);

    /* No arguments read STATE_NONE. */
    PassTiming none = report(NULL, 0);
    assert(none.state == STATE_NONE && none.passes == 1 && none.worst == 7);

    /* The answer is read before it is cleared, and every state is cleared. */
    const uint8_t keep[] = {STATE_RUN, 0xfe};
    assert(report(keep, 2).passes == 1);
    const uint8_t clear[] = {STATE_RUN, PASS_TIMING_CLEAR};
    PassTiming before = report(clear, 2);
    assert(before.passes == 1 && before.worst == 8);
    for (uint8_t state = 0; state < STATE_COUNT; ++state) {
        PassTiming after = read_state(state);
        assert(!after.passes && !after.mean && !after.worst && !after.late);
        assert(after.unit == COUNT_CYCLES && after.per_us == 144);
    }

    /* A state out of range and a short buffer are refused and write nothing. */
    uint8_t out[sizeof(PassTiming)];
    memset(out, GUARD, sizeof out);
    const uint8_t past[] = {STATE_COUNT};
    assert(pass_timing_report(past, 1, out, sizeof out) == 0);
    assert(pass_timing_report(keep, 1, out, sizeof out - 1) == 0);
    for (unsigned i = 0; i < sizeof out; ++i)
        assert(out[i] == GUARD);
}

int main(void)
{
    check_units();
    check_statistics();
    check_arguments();
    puts("Pass timing: units, mean, worst, late passes, arguments and clearing passed");
    return 0;
}
