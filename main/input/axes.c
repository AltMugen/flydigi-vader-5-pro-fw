#include "input/axes.h"
#include "base/ram_code.h"
#include "input/magnet_compensation.h"
#include "input/stick_pipeline.h"
#include "input/stick_shape.h"
#include <string.h>

static AxisState axis_state;

void axes_init(void)
{
    stick_init(&axis_state.sticks);
    trigger_guard_init(&axis_state.guard);
    trigger_stops_init(&axis_state.stops);
}

void axes_load(const StickRecord *record)
{
    stick_load(&axis_state.sticks, record->minimum, record->maximum, record->center, 15);
    trigger_load(&axis_state.sticks, (TriggerRange){record->lt_min, record->lt_max},
                 (TriggerRange){record->rt_min, record->rt_max});
}

void axes_store(StickRecord *record)
{
    const AxisLimits *limits = axes_limits();
    memcpy(record->minimum, limits->minimum, sizeof record->minimum);
    memcpy(record->maximum, limits->maximum, sizeof record->maximum);
    memcpy(record->center, limits->center, sizeof record->center);
    const TriggerRange *trigger = axes_trigger_ranges();
    record->lt_min = trigger[LEFT].minimum;
    record->lt_max = trigger[LEFT].maximum;
    record->rt_min = trigger[RIGHT].minimum;
    record->rt_max = trigger[RIGHT].maximum;
}

void axes_begin_run(void)
{
    trigger_guard_init(&axis_state.guard);
    stick_begin(&axis_state.sticks);
}

void axes_finish_run(TriggerRange left, TriggerRange right)
{
    stick_finish(&axis_state.sticks);
    trigger_load(&axis_state.sticks, left, right);
}

void axes_cancel_run(void)
{
    stick_cancel(&axis_state.sticks);
}

const AxisLimits *axes_limits(void)
{
    return stick_limits(&axis_state.sticks);
}

const TriggerRange *axes_trigger_ranges(void)
{
    return trigger_ranges(&axis_state.sticks);
}

const StickRun *axes_run(void)
{
    return stick_run(&axis_state.sticks);
}

static inline int trigger_position(int value, int finish, int start)
{
    enum { LOWER_MARGIN = 3400, UPPER_MARGIN = 800 };
    int low, high;
    bool inverted;
    if (finish <= start) {
        low = finish;
        high = start;
        inverted = false;
    } else {
        low = start;
        high = finish;
        inverted = true;
    }

    int span = high - low;
    int position = 0;
    if (span <= LOWER_MARGIN + UPPER_MARGIN) {
        /* Overlapping margins leave only the midpoint as a switch. */
        if (value < (low + high) / 2)
            return inverted ? 255 : 0;
        return inverted ? 0 : 255;
    }

    span -= LOWER_MARGIN + UPPER_MARGIN;
    if (value < low)
        value = low;
    if (value > high)
        value = high;
    int travel = value - low - LOWER_MARGIN;
    if (travel > 0)
        position = travel >= span ? 255 : (int)((unsigned)travel * 255 / span);
    return inverted ? 255 - position : position;
}

static inline int16_t invert_axis(int16_t value)
{
    return (int16_t)(value == INT16_MIN ? INT16_MAX : -value);
}

RAM_CODE void axes_update(uint16_t ms, const RawAxes *raw, const AxisOptions *options,
                          Controls *out)
{
    const int16_t sticks[4] = {(int16_t)raw->lx, (int16_t)raw->ly, (int16_t)raw->rx,
                               (int16_t)raw->ry};
    int16_t filtered[4] = {0};
    bool idle[2] = {true, true};

    const TriggerRange *range = trigger_ranges(&axis_state.sticks);
    uint8_t lt = trigger_position(raw->lt, range[LEFT].maximum, range[LEFT].minimum);
    uint8_t rt = trigger_position(raw->rt, range[RIGHT].maximum, range[RIGHT].minimum);
    TriggerValues triggers =
        trigger_stops(&axis_state.stops, out->buttons.lt, lt, out->buttons.rt, rt);
    out->lt = triggers.lt;
    out->rt = triggers.rt;
    out->lt_analog = triggers.lt_analog;
    out->rt_analog = triggers.rt_analog;

    if (!options->calibrating) {
        trigger_guard_update(&axis_state.guard, sticks, out->lt, out->rt, triggers.lt_analog,
                             triggers.rt_analog, ms, idle);
        stick_center_mask(&axis_state.sticks, (!idle[0]) | (!idle[1] << 1));
    } else {
        trigger_guard_init(&axis_state.guard);
        stick_center_mask(&axis_state.sticks, 0);
    }

    stick_auto_center(&axis_state.sticks, options->auto_center);
    process_sticks(&axis_state.sticks, sticks, filtered, ms);
    if (!options->calibrating) {
        stick_apply_radius(options->clamp_left, options->clamp_right, filtered);
        if (triggers.lt_analog)
            compensate_left(out->lt, filtered, filtered + 1);
        if (triggers.rt_analog)
            compensate_right(out->rt, filtered + 2, filtered + 3);
    }

    out->sticks[0] = invert_axis(filtered[0]);
    out->sticks[1] = invert_axis(filtered[1]);
    out->sticks[2] = filtered[2];
    out->sticks[3] = filtered[3];
    out->axes_valid = 1;
}
