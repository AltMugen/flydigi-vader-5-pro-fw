/* Turns the raw readings of the four stick axes into axis values: follows the
 * centers, scales to the calibrated travel, filters the rebound and holds
 * back jitter. */
#include "input/stick_pipeline.h"
#include "input/rebound.h"
#include "base/ram_code.h"
#include <stdbool.h>
#include <string.h>

/* BSS zero preserves the factory behaviour even before settings load. */
static bool debounce_disabled;
static bool rebound_disabled;

void stick_debounce_enable(bool enabled)
{
    debounce_disabled = !enabled;
}

bool stick_debounce_enabled(void)
{
    return !debounce_disabled;
}

void stick_rebound_enable(bool enabled)
{
    rebound_disabled = !enabled;
}

bool stick_rebound_enabled(void)
{
    return !rebound_disabled;
}

static inline void sample_axis(StickCalibration *cal, unsigned i, int32_t value)
{
    CenterWindow *axis = &cal->tracker.axis[i];
    if (!axis->started) {
        axis->minimum = axis->maximum = value;
        axis->started = true;
    } else {
        if (value < axis->minimum)
            axis->minimum = value;
        if (value > axis->maximum)
            axis->maximum = value;
    }
    axis->sum += value;
    --axis->remaining;
}

static inline int16_t scale_axis(const StickCalibration *cal, unsigned i, int32_t value,
                                 int32_t default_range)
{
    int32_t center = cal->limits.center[i];
    int32_t delta = value - center;
    if (delta > INT16_MAX)
        delta = INT16_MAX;
    if (delta < INT16_MIN)
        delta = INT16_MIN;

    int32_t above = default_range, below = default_range;
    int32_t low = cal->limits.minimum[i], high = cal->limits.maximum[i];
    if (low < high && center < high && center > low) {
        above = high - center;
        below = center - low;
    }
    if (delta >= 0) {
        if (above < 1)
            above = 1;
        /* delta is at most INT16_MAX and above at least 1, so the quotient
         * is at most INT16_MAX squared: it never comes near INT32_MAX, and
         * it saturates at INT16_MAX when the axis goes past its travel. */
        uint32_t scaled = (uint32_t)delta * INT16_MAX / (uint32_t)above;
        return (int16_t)(scaled > INT16_MAX ? INT16_MAX : scaled);
    }
    if (below < 1)
        below = 1;
    uint32_t scaled = (uint32_t)-delta * 32768 / below;
    return (int16_t)(scaled > 32768 ? INT16_MIN : -(int32_t)scaled);
}

static bool update_center(StickCalibration *cal, unsigned i, int32_t span)
{
    if (span <= cal->tracker.tolerance) {
        cal->limits.center[i] = cal->tracker.axis[i].sum / cal->tracker.window;
        return true;
    }
    return false;
}

/* During calibration the four axes can settle independently. */
static inline void calibrate_axis(StickCalibration *cal, unsigned i, int32_t value)
{
    CenterWindow *axis = &cal->tracker.axis[i];
    if (value < cal->run.low[i])
        cal->run.low[i] = value;
    if (value > cal->run.high[i])
        cal->run.high[i] = value;

    uint16_t window = cal->tracker.window;
    if (!axis->remaining || axis->remaining > window)
        reset_axis(axis, window);
    sample_axis(cal, i, value);

    int32_t span = axis->maximum - axis->minimum;
    if (axis->remaining) {
        if (span > cal->tracker.tolerance)
            reset_axis(axis, window);
        return;
    }
    if (update_center(cal, i, span))
        cal->run.centered[i] = true;
    reset_axis(axis, window);
}

static inline bool windows_stable(const StickCalibration *cal)
{
    for (uint8_t i = 0; i < STICK_AXES; ++i) {
        if (cal->tracker.axis[i].maximum - cal->tracker.axis[i].minimum > cal->tracker.tolerance)
            return false;
    }
    return true;
}

/* Outside calibration only move the centers when both sticks are at rest. */
static inline void follow_center(StickCalibration *cal, const int16_t *raw)
{
    bool track = false;
    if (cal->tracker.auto_center && !cal->tracker.disabled) {
        track = true;
        for (uint8_t i = 0; i < STICK_AXES; ++i) {
            if (!stick_near_center(cal, i, raw[i])) {
                track = false;
                break;
            }
        }
    }

    if (track) {
        for (uint8_t i = 0; i < STICK_AXES; ++i) {
            if (!cal->tracker.axis[i].remaining ||
                cal->tracker.axis[i].remaining > cal->tracker.window) {
                reset_windows(&cal->tracker);
                break;
            }
        }
        for (uint8_t i = 0; i < STICK_AXES; ++i)
            sample_axis(cal, i, raw[i]);

        if (windows_stable(cal)) {
            /* The windows count down together, so one answers for all. */
            if (!cal->tracker.axis[AXIS_LX].remaining) {
                for (uint8_t i = 0; i < STICK_AXES; ++i)
                    cal->limits.center[i] = cal->tracker.axis[i].sum / cal->tracker.window;
                reset_windows(&cal->tracker);
            }
        } else {
            reset_windows(&cal->tracker);
        }
    } else {
        reset_windows(&cal->tracker);
    }
}

static inline int16_t suppress_jitter(int16_t value, int16_t previous)
{
    enum { BAND = 24 };
    int32_t target = value;

    /* Preserve full travel despite the hysteresis at each end. */
    if (target > 32746)
        target = INT16_MAX + BAND;
    else if (target < -32747)
        target = INT16_MIN - BAND;

    int32_t delta = target - previous;
    int32_t output = previous;
    if (delta > BAND)
        output += delta - BAND;
    else if (delta < -BAND)
        output += delta + BAND;

    if (output <= INT16_MAX)
        return (int16_t)(output < INT16_MIN ? INT16_MIN : output);
    return INT16_MAX;
}

static void calibrate_sticks(StickCalibration *cal, const int16_t *raw, int16_t *axes,
                             int32_t range)
{
    for (uint8_t i = 0; i < STICK_AXES; ++i) {
        int32_t value = raw[i];
        calibrate_axis(cal, i, value);
        axes[i] = scale_axis(cal, i, value, range);
    }
}

static void filter_sticks(StickCalibration *cal, const int16_t *raw, int16_t *axes, int32_t range,
                          uint16_t ms)
{
    follow_center(cal, raw);
    for (uint8_t i = 0; i < STICK_AXES; ++i)
        axes[i] = scale_axis(cal, i, raw[i], range);

    if (rebound_disabled) {
        /* Track real samples even while bypassing output, so enabling the
         * filter again cannot resurrect a stale gate or ramp. */
        int16_t scratch[STICK_AXES];
        memcpy(scratch, axes, sizeof scratch);
        rebound_apply(&cal->rebound, scratch, ms);
    } else {
        rebound_apply(&cal->rebound, axes, ms);
    }
    for (int8_t i = 0; i < STICK_AXES; ++i) {
        int16_t output = debounce_disabled ? axes[i] : suppress_jitter(axes[i], cal->previous[i]);
        cal->previous[i] = output;
        axes[i] = output;
    }
}

RAM_CODE void process_sticks(StickCalibration *cal, const int16_t *raw, int16_t *axes, uint16_t ms)
{
    /* The boundary of the differential tests, which bring their own buffers.
     * axes_update(), the only caller in the firmware, never passes NULL. */
    if (!cal || !raw || !axes)
        return;
    int32_t range = cal->default_range;
    if (cal->run.active)
        calibrate_sticks(cal, raw, axes, range);
    else
        filter_sticks(cal, raw, axes, range, ms);
}
