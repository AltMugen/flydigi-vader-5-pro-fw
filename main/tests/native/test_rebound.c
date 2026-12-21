/* The filter that holds back the swing of a stick that was let go, one sample
 * at a time. The numbers come from the names and comments of its constants. */
#include "base/trace.h"
#include "input/rebound.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    GATE_SHIFT = 6, /* an open gate divides by 64 */
    RAMP_MS = 24,   /* six steps of 4 ms back to full scale */
    CENTER = 6553,  /* 20 % of travel */
    SETTLED = 327,  /* 1 % of travel */
};

/* Set in tests/native/trace.c, read by its trace_wanted(). */
extern uint16_t native_trace_flags;

static Rebound filter;
static int16_t axes[4];

static void fail(const char *what, int at)
{
    printf("%s: at %d the output is %d, %d, %d, %d\n", what, at, axes[0], axes[1], axes[2],
           axes[3]);
    exit(1);
}

/* An axis divided by a power of two, rounded down. */
static int16_t scaled(int value, unsigned shift)
{
    return (int16_t)floor(value / (double)(1 << shift));
}

/* One sample of the left stick, with the right one at rest. */
static void feed_ms(int x, int y, uint16_t ms)
{
    axes[0] = x;
    axes[1] = y;
    axes[2] = axes[3] = 0;
    rebound_apply(&filter, axes, ms);
    if (axes[2] || axes[3])
        fail("the stick at rest moved", x);
}

static void feed(int x, int y)
{
    feed_ms(x, y, 1);
}

static bool held_back(void)
{
    return filter.stick[0].gate.active;
}

static void expect_shift(int x, int y, unsigned shift, const char *what, int at)
{
    if (axes[0] != scaled(x, shift) || axes[1] != scaled(y, shift))
        fail(what, at);
}

/* A stick held aside, let go, and caught by the filter at x, which is in the
 * center or past it. That sample is the first millisecond of the gate. */
static void let_go(int x)
{
    rebound_init(&filter);
    for (unsigned i = 0; i < 5; ++i) {
        feed(30000, 0);
        expect_shift(30000, 0, 0, "a stick held aside", i);
    }
    feed(15000, 0);
    expect_shift(15000, 0, 0, "a stick let go", 0);
    assert(!held_back());
    feed(x, 0);
    assert(held_back());
    expect_shift(x, 0, GATE_SHIFT, "the first sample held back", 0);
}

/* Holds the stick at x and returns the millisecond in which the gate ends.
 * first is the millisecond of the first sample. */
static unsigned ends_at(int x, unsigned first)
{
    for (unsigned ms = first; ms < 1000; ++ms) {
        feed(x, 0);
        expect_shift(x, 0, GATE_SHIFT, "a stick held back", ms);
        if (!held_back())
            return ms;
    }
    fail("a gate that does not end", x);
    return 0;
}

/* The stick gets its scale back in steps. The sample that ended the gate was
 * the first millisecond of the ramp. */
static void expect_ramp(int x, int y)
{
    for (int ms = 1; ms < RAMP_MS; ++ms) {
        feed(x, y);
        expect_shift(x, y, GATE_SHIFT - ms / 4, "the way back to full scale", ms);
    }
    for (unsigned i = 0; i < 100; ++i) {
        feed(x, y);
        expect_shift(x, y, 0, "full scale", i);
    }
}

static void check_overshoot(void)
{
    static const int16_t swing[] = {-9000, -14000, -11000, -5000, 4000, 8000, 3000, -2000};
    let_go(1000);
    for (unsigned i = 0; i < sizeof swing / sizeof *swing; ++i) {
        feed(swing[i], swing[i] / 4);
        assert(held_back());
        expect_shift(swing[i], swing[i] / 4, GATE_SHIFT, "an overshoot", i);
    }
    /* Eight milliseconds at rest end it. */
    assert(ends_at(0, 1) == 8);
    expect_ramp(20000, -10001);

    /* All of this is measured in time, not in samples. */
    let_go(0);
    feed_ms(0, 0, 4);
    assert(held_back());
    feed_ms(0, 0, 4);
    assert(!held_back());
    for (unsigned shift = 5; shift; --shift) {
        feed_ms(20000, 0, 4);
        expect_shift(20000, 0, shift, "a ramp in steps of 4 ms", shift);
    }
    feed_ms(20000, 0, 4);
    expect_shift(20000, 0, 0, "after a ramp in steps of 4 ms", 0);

    /* Let go again before the ramp is over, the stick is held back again. */
    let_go(0);
    assert(ends_at(0, 2) == 8);
    feed(30000, 0);
    feed(15000, 0);
    feed(0, 0);
    assert(held_back());
    for (int ms = 2; ms < 36; ++ms) {
        feed(-12000, 0);
        expect_shift(-12000, 0, GATE_SHIFT, "let go during the ramp", ms);
    }
    puts("A stick that overshoots passed");
}

static void check_rest(void)
{
    /* At rest means within 1 % of travel. Otherwise the gate waits for 40 ms
     * without a reversal. */
    let_go(SETTLED);
    assert(ends_at(SETTLED, 2) == 8);
    let_go(SETTLED + 1);
    assert(ends_at(SETTLED + 1, 2) == 40);

    /* A twitch starts the eight milliseconds over. */
    let_go(0);
    for (unsigned ms = 2; ms < 8; ++ms)
        feed(0, 0);
    feed(1000, 0);
    assert(held_back() && ends_at(0, 1) == 8);
    puts("A stick that comes to rest passed");
}

static void check_opening(void)
{
    /* Two samples of 2500 a millisecond are not above 5000 together. */
    for (int step = 2500; step <= 2501; ++step) {
        bool fast = step > 2500;
        rebound_init(&filter);
        for (int x = 6500 + 3 * step; x > 6500; x -= step) {
            feed(x, 0);
            expect_shift(x, 0, 0, "a stick on its way", x);
        }
        feed(6500, 0);
        assert(held_back() == fast);
        expect_shift(6500, 0, fast ? GATE_SHIFT : 0, "the speed of the return", step);
    }

    /* The speed is per millisecond, and no time at all counts as one. */
    static const struct {
        uint16_t ms;
        bool held;
    } intervals[] = {{0, true}, {1, true}, {2, false}, {4, false}};
    for (unsigned i = 0; i < sizeof intervals / sizeof *intervals; ++i) {
        rebound_init(&filter);
        for (int x = 28000; x >= 3000; x -= 5000)
            feed_ms(x, 0, intervals[i].ms);
        assert(held_back() == intervals[i].held);
    }

    /* The center begins at 20 % of travel. */
    for (int x = CENTER; x <= CENTER + 1; ++x) {
        rebound_init(&filter);
        feed(30000, 0);
        feed(18000, 0);
        feed(x, 0);
        assert(held_back() == (x == CENTER));
    }

    /* A stick can pass the center between two samples, or pass beside it. */
    for (int y = CENTER; y <= CENTER + 1; ++y) {
        rebound_init(&filter);
        feed(25000, y);
        feed(20000, y);
        feed(-20000, y);
        assert(held_back() == (y == CENTER));
        expect_shift(-20000, y, y == CENTER ? GATE_SHIFT : 0, "passing the center", y);
    }

    /* One jump of a stick at rest is not a return. */
    rebound_init(&filter);
    for (unsigned i = 0; i < 3; ++i)
        feed(30000, 0);
    feed(5000, 0);
    expect_shift(5000, 0, 0, "a single jump", 0);
    assert(!held_back());

    /* Pushing out from the center is not held back, however fast. */
    rebound_init(&filter);
    for (int x = 0; x <= 32000; x += 8000) {
        feed(x, -x);
        expect_shift(x, -x, 0, "a push from the center", x);
    }
    puts("What opens a gate passed");
}

/* Lets go at 10000 on the far side and swings there between 15000 and 20000,
 * without a crossing and short of the edge, up to the given millisecond. */
static void swing_until(unsigned last)
{
    let_go(-10000);
    for (unsigned ms = 2; ms <= last; ++ms) {
        int x = ms / 5 % 2 ? -20000 : -15000;
        feed(x, 0);
        assert(held_back());
        expect_shift(x, 0, GATE_SHIFT, "a stick that keeps swinging", ms);
    }
}

static void check_reversal(void)
{
    /* Thrown from one side to the other and held there: after eight
     * milliseconds at the edge it is taken for a push. */
    rebound_init(&filter);
    feed(30000, 0);
    feed(10000, 0);
    feed(-10000, 0);
    assert(held_back());
    assert(ends_at(-30000, 1) == 8);
    expect_ramp(-30000, 0);

    /* The edge is at 90 % of travel. Short of it the gate waits for 40 ms
     * without a reversal. */
    let_go(-10000);
    assert(ends_at(-29490, 2) == 9);
    let_go(-10000);
    assert(ends_at(-29489, 2) == 40);

    /* A stick that leaves the edge starts its eight milliseconds over. */
    let_go(-10000);
    for (unsigned i = 0; i < 7; ++i)
        feed(-30000, 0);
    feed(-25000, 0);
    assert(held_back() && ends_at(-30000, 1) == 8);

    /* The edge is at 80 % once the gate has held for 40 ms, and at 70 % from
     * 100 ms. */
    swing_until(32);
    assert(ends_at(-26213, 33) == 48);
    swing_until(32);
    assert(ends_at(-26212, 33) > 48);
    swing_until(50);
    assert(ends_at(-26213, 51) == 58);
    swing_until(50);
    assert(ends_at(-22936, 51) > 58);
    swing_until(92);
    assert(ends_at(-22936, 93) == 108);
    swing_until(92);
    assert(ends_at(-22935, 93) > 108);
    puts("A deliberate reversal passed");
}

static void check_limits(void)
{
    /* Whatever the stick does, the gate ends after 240 ms. */
    swing_until(239);
    feed(-15000, 0);
    assert(!held_back());

    /* Noise is no reversal: the gate ends after 40 ms as if the stick stood
     * still. A larger swing goes on until the limit. */
    static const struct {
        int swing;
        unsigned end;
    } cases[] = {{200, 40}, {500, 240}};
    for (unsigned i = 0; i < sizeof cases / sizeof *cases; ++i) {
        let_go(-10000);
        unsigned ms = 1;
        while (held_back() && ms < 1000) {
            ++ms;
            feed(-15000 - (ms % 2 ? cases[i].swing : 0), 0);
        }
        assert(ms == cases[i].end);
    }
    puts("The longest gate passed");
}

/* A swing to one side, back into the center at 11 ms, then to the other side
 * and into the center again at `end`. Returns whether the stick is still held
 * back at that moment. */
static bool held_after_swings(int first, int second, unsigned end)
{
    enum { TURN = 11 };
    let_go(0);
    for (unsigned ms = 2; ms < end; ++ms) {
        if (ms < TURN)
            feed(-first, 0);
        else
            feed(ms == TURN ? 3000 : second, 0);
        assert(held_back());
    }
    feed(3000, 0);
    return held_back();
}

static void check_growth(void)
{
    /* A rebound dies down. A swing more than 60 % above the one before ends
     * the gate, if it is 40 ms old by then. */
    assert(!held_after_swings(8000, 14000, 42));
    assert(!held_after_swings(8000, 14000, 40));
    assert(held_after_swings(8000, 14000, 39));
    assert(held_after_swings(8000, 12000, 42));
    assert(held_after_swings(14000, 8000, 42));
    puts("Growing swings passed");
}

static void check_both_sticks(void)
{
    /* One stick is held back, the other passes untouched, either way round. */
    static const int16_t release[] = {30000, 15000, 0, -9000, -12000, -9000};
    for (unsigned side = 0; side < 2; ++side) {
        int16_t *released = axes + 2 * side, *other = axes + 2 - 2 * side;
        rebound_init(&filter);
        for (int i = 0; i < 6; ++i) {
            released[0] = 0;
            released[1] = release[i];
            other[0] = 12345 + i;
            other[1] = -23456;
            rebound_apply(&filter, axes, 1);
            if (released[0] || released[1] != scaled(release[i], i < 2 ? 0 : GATE_SHIFT))
                fail("the stick let go", i);
            if (other[0] != 12345 + i || other[1] != -23456)
                fail("the other stick", i);
        }
    }
    puts("Two sticks on their own passed");
}

static void check_reset(void)
{
    /* Nothing is left of a gate, of a ramp or of the motion before. */
    let_go(0);
    rebound_init(&filter);
    feed(-12000, 500);
    expect_shift(-12000, 500, 0, "after a reset in a gate", 0);

    let_go(0);
    assert(ends_at(0, 2) == 8);
    rebound_init(&filter);
    feed(-12000, 500);
    expect_shift(-12000, 500, 0, "after a reset in a ramp", 0);

    rebound_init(&filter);
    feed(30000, 0);
    feed(15000, 0);
    rebound_init(&filter);
    feed(5000, 0);
    expect_shift(5000, 0, 0, "after a reset on the way", 0);

    /* A call without a filter or without axes does nothing. */
    rebound_init(NULL);
    Rebound before = filter;
    rebound_apply(&filter, NULL, 1);
    assert(!memcmp(&before, &filter, sizeof before));
    static const int16_t given[4] = {1, 2, 3, 4};
    memcpy(axes, given, sizeof axes);
    rebound_apply(NULL, axes, 1);
    assert(!memcmp(axes, given, sizeof axes));
    puts("A reset passed");
}

static uint32_t random_word(void)
{
    static uint32_t state = 1;
    state = state * 1664525 + 1013904223;
    return state >> 8;
}

static int random_axis(void)
{
    return (int)(random_word() % 65536) - 32768;
}

/* Any motion at all. The output is the input divided by one power of two up to
 * 64 on both axes, no gate outlasts its limit, and the axes are alike: the
 * right stick repeats the left with its axes swapped. Tracing changes nothing. */
static void check_any_motion(void)
{
    static Rebound traced;
    rebound_init(&filter);
    rebound_init(&traced);
    int x = 0, y = 0;
    unsigned held_ms = 0, gates = 0, dwell = 0;
    for (unsigned i = 0; i < 200000; ++i) {
        if (dwell) {
            --dwell;
        } else {
            x = random_axis();
            y = random_word() % 4 ? x / 8 : random_axis();
            if (!(random_word() % 16))
                x = y = INT16_MIN;
            dwell = random_word() % (random_word() % 4 ? 3 : 60);
        }
        uint16_t ms = random_word() % 8 ? 1 : random_word() % 5;
        int16_t copy[4] = {x, y, y, x};
        memcpy(axes, copy, sizeof axes);
        bool before = held_back();
        rebound_apply(&filter, axes, ms);
        native_trace_flags = TRACE_REBOUND;
        rebound_apply(&traced, copy, ms);
        native_trace_flags = 0;

        unsigned shift = 0;
        while (shift < GATE_SHIFT && (axes[0] != scaled(x, shift) || axes[1] != scaled(y, shift)))
            ++shift;
        expect_shift(x, y, held_back() ? GATE_SHIFT : shift, "any motion", i);
        if (axes[2] != axes[1] || axes[3] != axes[0])
            fail("the two sticks differ", i);
        if (memcmp(copy, axes, sizeof axes))
            fail("the trace changed something", i);

        if (held_back() && !before) {
            ++gates;
            held_ms = 0;
        }
        held_ms += ms ? ms : 1;
        assert(!held_back() || held_ms < 240);
    }
    assert(gates > 1000);
    puts("Any motion passed");
}

int main(void)
{
    check_overshoot();
    check_rest();
    check_opening();
    check_reversal();
    check_limits();
    check_growth();
    check_both_sticks();
    check_reset();
    check_any_motion();
    return 0;
}
