/* Where the sticks rest and how far they travel, by input/stick.c and the
 * pipeline: a calibration run, the centers that follow the sticks, and the
 * triggers that hold the centers. The window is two samples here instead of
 * two and a half seconds. */
#include "input/stick.h"
#include "input/stick_pipeline.h"
#include "input/triggers.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const int32_t default_center[STICK_AXES] = {11892, 11302, 11548, 11846};

static StickCalibration cal;
static int16_t axes[STICK_AXES];

static void expect_axes(const int32_t *got, int32_t lx, int32_t ly, int32_t rx, int32_t ry)
{
    assert(got[AXIS_LX] == lx && got[AXIS_LY] == ly);
    assert(got[AXIS_RX] == rx && got[AXIS_RY] == ry);
}

static void set_axes(int32_t *out, int32_t lx, int32_t ly, int32_t rx, int32_t ry)
{
    out[AXIS_LX] = lx;
    out[AXIS_LY] = ly;
    out[AXIS_RX] = rx;
    out[AXIS_RY] = ry;
}

static void check_run(void)
{
    stick_init(&cal);
    int32_t *center = cal.limits.center;
    assert(!memcmp(center, default_center, sizeof default_center));
    stick_begin(&cal);
    const StickRun *run = stick_run(&cal);
    assert(run->active);
    for (unsigned i = 0; i < STICK_AXES; ++i) {
        assert(run->low[i] == INT32_MAX && run->high[i] == INT32_MIN);
        assert(run->saved[i] == default_center[i] && !run->centered[i]);
    }

    /* Cancelling restores the centers, once. */
    set_axes(center, 11500, 11600, 11700, 11800);
    stick_cancel(&cal);
    assert(!memcmp(center, default_center, sizeof default_center));
    set_axes(center, 11500, 11600, 11700, 11800);
    stick_cancel(&cal);
    expect_axes(center, 11500, 11600, 11700, 11800);

    /* An axis without a center of its own falls back to the saved one. An axis
     * without a sample keeps its limits. Only a span above 4000 is trimmed. */
    stick_begin(&cal);
    memcpy(center, default_center, sizeof default_center);
    set_axes(cal.run.low, 5000, 9000, 8000, 15000);
    set_axes(cal.run.high, 18000, 13000, 12001, 10000);
    cal.run.centered[AXIS_LX] = cal.run.centered[AXIS_RX] = true;
    stick_finish(&cal);
    expect_axes(center, default_center[AXIS_LX], 11600, default_center[AXIS_RX],
                default_center[AXIS_RY]);
    expect_axes(cal.limits.minimum, 7000, 9000, 10000, 7026);
    expect_axes(cal.limits.maximum, 16000, 13000, 10001, 18467);
    assert(!run->active);
    puts("Stick centers, cancellation and the trimming of travel passed");
}

static void sample(int lx, int ly, int rx, int ry)
{
    const int16_t raw[STICK_AXES] = {lx, ly, rx, ry};
    process_sticks(&cal, raw, axes, 1);
}

/* The default centers, each axis moved by the same amount and RY by more. */
static void sample_near(int offset, int ry)
{
    const int32_t *c = default_center;
    sample(c[AXIS_LX] + offset, c[AXIS_LY] + offset, c[AXIS_RX] + offset, c[AXIS_RY] + offset + ry);
}

static void expect_limits(void)
{
    sample(INT16_MIN, INT16_MAX, INT16_MIN, INT16_MAX);
    for (unsigned i = 0; i < STICK_AXES; ++i)
        assert(axes[i] == (i % 2 ? INT16_MAX : INT16_MIN));
}

static void check_centers(void)
{
    stick_init(&cal);
    cal.tracker.window = 2;
    const int32_t *center = stick_limits(&cal)->center;

    /* Motion inside the band of 24 is ignored. */
    sample_near(1, 0);
    for (unsigned i = 0; i < STICK_AXES; ++i)
        assert(axes[i] == 0);
    expect_limits();

    /* One moving axis spoils the window of all four, whether it leaves the
     * middle or only spreads wider than 80. */
    sample_near(10, 0);
    sample_near(10, 3000);
    sample_near(10, 0);
    sample_near(10, 81);
    sample_near(10, 0);
    assert(!memcmp(center, default_center, sizeof default_center));
    sample_near(10, 0);
    for (unsigned i = 0; i < STICK_AXES; ++i)
        assert(center[i] == default_center[i] + 10);

    /* A run takes each axis that stands still on its own. */
    stick_begin(&cal);
    sample_near(0, 0);
    sample_near(10, 3000);
    for (unsigned i = 0; i < STICK_AXES; ++i) {
        bool still = i != AXIS_RY;
        assert(center[i] == default_center[i] + (still ? 5 : 10));
        assert(stick_run(&cal)->centered[i] == still);
    }
    expect_limits();
    puts("Automatic and manual centers and the limits of an axis passed");
}

static void check_debounce(void)
{
    /* Disable only the final 24-count hysteresis. Small motion comes through,
     * center tracking still works, and the previous sample stays current. */
    stick_init(&cal);
    assert(stick_debounce_enabled());
    stick_auto_center(&cal, false);
    sample_near(1, 0);
    for (unsigned i = 0; i < STICK_AXES; ++i)
        assert(axes[i] == 0);
    stick_debounce_enable(false);
    sample_near(1, 0);
    int16_t small[STICK_AXES];
    memcpy(small, axes, sizeof small);
    for (unsigned i = 0; i < STICK_AXES; ++i) {
        assert(axes[i] > 0 && axes[i] <= 24);
        assert(cal.previous[i] == axes[i]);
    }
    stick_debounce_enable(true);
    sample_near(1, 0);
    assert(!memcmp(small, axes, sizeof small));
    expect_limits();
    stick_debounce_enable(false);
    expect_limits();
    stick_init(&cal);
    cal.tracker.window = 2;
    sample_near(10, 0);
    sample_near(10, 0);
    for (unsigned i = 0; i < STICK_AXES; ++i) {
        assert(cal.limits.center[i] == default_center[i] + 10);
        assert(axes[i] == 0);
    }
    /* Identical manual calibration independent of filter state. */
    stick_init(&cal);
    stick_begin(&cal);
    sample_near(40, 100);
    StickCalibration saved = cal;
    int16_t unfiltered[STICK_AXES];
    memcpy(unfiltered, axes, sizeof unfiltered);
    stick_debounce_enable(true);
    stick_init(&cal);
    stick_begin(&cal);
    sample_near(40, 100);
    assert(!memcmp(unfiltered, axes, sizeof unfiltered));
    assert(!memcmp(&cal, &saved, sizeof cal));
    puts("Debounce bypass, no stale previous axis, endpoints, auto/manual center passed");
}

/* Full-pipeline release with an opposite-side overshoot from a held edge.
 * Compare two instances consuming the same samples; only output filtering
 * may differ while disabled, not the rebound detector or calibration. */
static void check_rebound(void)
{
    StickCalibration on, off;
    int16_t filtered[STICK_AXES], bypassed[STICK_AXES];
    stick_init(&on);
    stick_auto_center(&on, false);
    for (unsigned i = 0; i < STICK_AXES; ++i) {
        on.limits.center[i] = 0;
        on.limits.minimum[i] = -10000;
        on.limits.maximum[i] = 10000;
    }
    off = on;
    assert(stick_rebound_enabled());
    stick_debounce_enable(false);
    const int16_t release[] = {9156, 9156, 9156, 9156, 9156, 4578, -1200, 900, -600, 300};
    for (unsigned i = 0; i < sizeof release / sizeof *release; ++i) {
        int16_t x = release[i];
        const int16_t raw[STICK_AXES] = {x, 0, 0, -x};
        stick_rebound_enable(true);
        process_sticks(&on, raw, filtered, 1);
        stick_rebound_enable(false);
        process_sticks(&off, raw, bypassed, 1);
        assert(!memcmp(&on.rebound, &off.rebound, sizeof on.rebound));
        assert(!memcmp(&on.limits, &off.limits, sizeof on.limits));
        assert(off.previous[0] == bypassed[0]);
        if (i < 6)
            assert(!memcmp(filtered, bypassed, sizeof filtered));
        if (i == 6) {
            assert(on.rebound.stick[LEFT].gate.active);
            assert(on.rebound.stick[RIGHT].gate.active);
            assert(bypassed[0] < -3900 && bypassed[3] > 3900);
            assert(filtered[0] > -100 && filtered[3] < 100);
        }
    }
    stick_rebound_enable(true);
    const int16_t tail[STICK_AXES] = {-200, 0, 0, 200};
    process_sticks(&off, tail, bypassed, 1);
    process_sticks(&on, tail, filtered, 1);
    assert(!memcmp(filtered, bypassed, sizeof filtered));
    assert(!memcmp(&on.rebound, &off.rebound, sizeof on.rebound));

    /* Small jitter still suppressed when rebound is independently off. */
    stick_init(&cal);
    stick_auto_center(&cal, false);
    stick_rebound_enable(false);
    stick_debounce_enable(true);
    sample_near(1, 0);
    for (unsigned i = 0; i < STICK_AXES; ++i)
        assert(!axes[i]);
    stick_debounce_enable(false);
    sample_near(1, 0);
    for (unsigned i = 0; i < STICK_AXES; ++i)
        assert(axes[i] > 0 && axes[i] <= 24);
    expect_limits();
    stick_init(&cal);
    stick_begin(&cal);
    sample_near(40, 100);
    StickCalibration saved = cal;
    memcpy(bypassed, axes, sizeof bypassed);
    stick_rebound_enable(true);
    stick_debounce_enable(true);
    stick_init(&cal);
    stick_begin(&cal);
    sample_near(40, 100);
    assert(!memcmp(bypassed, axes, sizeof bypassed));
    assert(!memcmp(&cal, &saved, sizeof cal));
    puts("Rebound release, overshoot, live detector history, independent jitter and calibration "
         "passed");
}

static TriggerGuard guard;

/* One pass of the triggers. Both answers must agree with what is held. */
static void pull(uint8_t lt, uint8_t rt, uint16_t ms, uint16_t left, uint16_t right)
{
    bool idle[SIDES];
    trigger_guard_update(&guard, axes, lt, rt, true, true, ms, idle);
    assert(guard.timeout[LEFT] == left && guard.timeout[RIGHT] == right);
    assert(idle[LEFT] == !left && idle[RIGHT] == !right);
    assert(guard.held[LEFT] == !idle[LEFT] && guard.held[RIGHT] == !idle[RIGHT]);
}

static void check_guard(void)
{
    /* Above 25 a trigger is pulled. It counts as idle after a second at 0. */
    trigger_guard_init(&guard);
    pull(25, 26, 10, 0, 1000);
    pull(26, 0, 0, 1000, 999);
    pull(1, 0, 998, 1000, 1);
    pull(0, 0, 1, 999, 0);
    pull(25, 255, 1, 1000, 1000);

    /* A trigger at its digital stop holds nothing. */
    bool idle[SIDES];
    trigger_guard_update(&guard, axes, 255, 0, false, true, 1, idle);
    assert(idle[LEFT] && !idle[RIGHT] && !guard.held[LEFT] && guard.timeout[LEFT] == 0);
    assert(guard.timeout[RIGHT] == 999);
    pull(0, 0, UINT16_MAX, 0, 0);
    puts("The trigger guard's threshold, timeout and digital stop passed");
}

int main(void)
{
    check_run();
    check_centers();
    check_debounce();
    check_rebound();
    check_guard();
    return 0;
}
