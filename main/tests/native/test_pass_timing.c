/* The timing of the main loop's passes: the mean, the worst case and the late
 * passes by state and by step, the units, the request's arguments and
 * clearing. */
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

static StepTiming read_step(uint8_t state, uint8_t step)
{
    const uint8_t args[] = {state, 0, step};
    uint8_t out[sizeof(PassTiming)];
    assert(pass_timing_report(args, sizeof args, out, sizeof out) == sizeof(StepTiming));
    StepTiming result;
    memcpy(&result, out, sizeof result);
    assert(result.state == state && result.step == step && result.steps == STEP_COUNT);
    return result;
}

/* A pass of one step that took count. */
static void record_pass(RunState state, uint32_t count)
{
    const uint32_t spent[STEP_COUNT] = {[STEP_OTHER] = count};
    pass_timing_record(state, spent);
}

static void check_units(void)
{
    pass_timing_start(COUNT_NONE);
    PassTiming none = read_state(STATE_RUN);
    assert(none.unit == COUNT_NONE && none.per_us == 1 && !none.passes && !none.mean);

    pass_timing_start(COUNT_MICROSECONDS);
    record_pass(STATE_RUN, 999);
    record_pass(STATE_RUN, 1000);
    PassTiming us = read_state(STATE_RUN);
    assert(us.unit == COUNT_MICROSECONDS && us.per_us == 1 && us.late == 1);

    pass_timing_start(COUNT_CYCLES);
    PassTiming cleared = read_state(STATE_RUN);
    assert(cleared.unit == COUNT_CYCLES && cleared.per_us == 144 && !cleared.passes);
    record_pass(STATE_RUN, 143999);
    record_pass(STATE_RUN, 144000);
    assert(read_state(STATE_RUN).late == 1);
}

static void check_statistics(void)
{
    pass_timing_start(COUNT_CYCLES);
    /* A total past 32 bits keeps its mean. */
    for (int i = 0; i < 3; ++i)
        record_pass(STATE_COMPANION, 0xfffffff0u);
    record_pass(STATE_COMPANION, 3);
    PassTiming c = read_state(STATE_COMPANION);
    assert(c.state == STATE_COMPANION && c.passes == 4);
    assert(c.mean == (uint32_t)((3ull * 0xfffffff0u + 3) / 4));
    assert(c.worst == 0xfffffff0u && c.late == 3);

    record_pass(STATE_RUN_WIRELESS, 10);
    record_pass(STATE_RUN_WIRELESS, 21);
    PassTiming w = read_state(STATE_RUN_WIRELESS);
    assert(w.passes == 2 && w.mean == 15 && w.worst == 21 && !w.late);
    assert(read_state(STATE_COMPANION).passes == 4);

    /* Out of range is not kept anywhere. */
    record_pass(STATE_COUNT, 5);
    record_pass((RunState)255, 5);
    for (uint8_t state = 0; state < STATE_COUNT; ++state)
        if (state != STATE_COMPANION && state != STATE_RUN_WIRELESS)
            assert(!read_state(state).passes);
}

static void check_steps(void)
{
    pass_timing_start(COUNT_CYCLES);
    /* The whole is the sum of the steps, whatever its own place holds. */
    const uint32_t first[STEP_COUNT] = {
        [STEP_WHOLE] = 7000, [STEP_BOARD] = 30, [STEP_REPORTS] = 11, [STEP_DOCK] = 1};
    const uint32_t second[STEP_COUNT] = {[STEP_BOARD] = 21, [STEP_REPORTS] = 1};
    pass_timing_record(STATE_FACTORY, first);
    pass_timing_record(STATE_FACTORY, second);

    PassTiming whole = read_state(STATE_FACTORY);
    assert(whole.passes == 2 && whole.mean == (42 + 22) / 2 && whole.worst == 42);
    StepTiming board = read_step(STATE_FACTORY, STEP_BOARD);
    assert(board.unit == COUNT_CYCLES && board.per_us == 144 && board.passes == 2);
    assert(board.mean == (30 + 21) / 2 && board.worst == 30);
    StepTiming reports = read_step(STATE_FACTORY, STEP_REPORTS);
    assert(reports.mean == (11 + 1) / 2 && reports.worst == 11);
    StepTiming dock = read_step(STATE_FACTORY, STEP_DOCK);
    assert(dock.passes == 2 && dock.mean == 0 && dock.worst == 1);
    assert(!read_step(STATE_FACTORY, STEP_MAPPING).worst);
    assert(!read_step(STATE_RUN, STEP_BOARD).passes);

    /* A step's total past 32 bits keeps its mean. */
    pass_timing_start(COUNT_CYCLES);
    for (int i = 0; i < 3; ++i)
        record_pass(STATE_RUN, 0xfffffff0u);
    assert(read_step(STATE_RUN, STEP_OTHER).mean == 0xfffffff0u);

    /* STEP_WHOLE is the answer without a step. */
    const uint8_t whole_args[] = {STATE_RUN, 0, STEP_WHOLE};
    assert(report(whole_args, 3).late == 3);

    /* A step past the last one is refused and clears nothing; a step that is
     * read may clear. */
    uint8_t out[sizeof(PassTiming)];
    const uint8_t past[] = {STATE_RUN, PASS_TIMING_CLEAR, STEP_COUNT};
    assert(pass_timing_report(past, sizeof past, out, sizeof out) == 0);
    const uint8_t clear[] = {STATE_RUN, PASS_TIMING_CLEAR, STEP_OTHER};
    assert(pass_timing_report(clear, sizeof clear, out, sizeof out) == sizeof(StepTiming));
    StepTiming last;
    memcpy(&last, out, sizeof last);
    assert(last.passes == 3 && !read_state(STATE_RUN).passes);
    assert(!read_step(STATE_RUN, STEP_OTHER).worst);
}

static void check_arguments(void)
{
    pass_timing_start(COUNT_CYCLES);
    record_pass(STATE_NONE, 7);
    record_pass(STATE_RUN, 8);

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

    /* The pass that clears is not kept, and the next one is. */
    record_pass(STATE_RUN, 9);
    assert(!read_state(STATE_RUN).passes);
    record_pass(STATE_RUN, 8);
    assert(read_state(STATE_RUN).passes == 1);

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
    check_steps();
    check_arguments();
    puts("Pass timing: units, mean, worst, late passes, steps, arguments and clearing passed");
    return 0;
}
