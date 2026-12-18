#include "stick.h"
#include <string.h>

static inline void reset_axis(CenterWindow *axis, uint16_t window)
{
    axis->sum = 0;
    axis->minimum = 0;
    axis->maximum = 0;
    axis->remaining = window;
    axis->started = 0;
}

static inline void reset_windows(StickCalibration *cal)
{
    for (unsigned i = 0; i < 4; ++i)
        reset_axis(&cal->axis[i], cal->window);
}

static inline int32_t magnitude_between(int32_t a, int32_t b)
{
    int32_t distance = a - b;
    if (distance < 0)
        distance = -distance;
    return distance;
}

uint8_t stick_near_center(const StickCalibration *cal, unsigned axis, int32_t value)
{
    if (cal && axis != 4) {
        int32_t range = magnitude_between(cal->maximum[axis], cal->minimum[axis]);
        int32_t radius = range * 5 >> 5;
        if (radius <= 0)
            return 0;
        int32_t distance = magnitude_between(value, cal->center[axis]);
        return distance < radius;
    }
    return 0;
}

void stick_init(StickCalibration *cal)
{
    if (!cal)
        return;
    memset(cal, 0, sizeof *cal);
    cal->window = 2500;
    cal->tolerance = 80;
    cal->default_range = 6000;
    cal->auto_center = 1;
    for (unsigned i = 0; i < 4; ++i) {
        cal->axis[i].remaining = cal->window;
        cal->low[i] = INT32_MAX;
        cal->high[i] = INT32_MIN;
    }
    cal->minimum[0] = 6673;
    cal->maximum[0] = 16252;
    cal->center[0] = 11892;
    cal->minimum[1] = 5828;
    cal->maximum[1] = 17469;
    cal->center[1] = 11302;
    cal->minimum[2] = 6192;
    cal->maximum[2] = 16029;
    cal->center[2] = 11548;
    cal->minimum[3] = 7026;
    cal->maximum[3] = 18467;
    cal->center[3] = 11846;
    cal->lt_min = 7018;
    cal->lt_max = 21463;
    cal->rt_min = 7090;
    cal->rt_max = 21812;
    rebound_init(&cal->rebound);
    cal->previous_state = -1;
}

void stick_load(StickCalibration *cal, const int32_t *minimum, const int32_t *maximum,
                const int32_t *center, uint8_t mask)
{
    if (!cal || !minimum || !maximum || !center)
        return;
    for (uint8_t i = 0; i < 4; ++i) {
        if (mask & (uint8_t)(1 << i)) {
            cal->minimum[i] = minimum[i];
            cal->maximum[i] = maximum[i];
            cal->center[i] = center[i];
        }
    }
    reset_windows(cal);
    rebound_init(&cal->rebound);
    cal->elapsed[0] = cal->elapsed[1] = 0;
}

void stick_begin(StickCalibration *cal)
{
    if (!cal)
        return;
    cal->calibrating = 1;
    for (unsigned i = 0; i < 4; ++i) {
        cal->low[i] = INT32_MAX;
        cal->high[i] = INT32_MIN;
        cal->saved[i] = cal->center[i];
        cal->centered[i] = 0;
    }
    reset_windows(cal);
}

void stick_finish(StickCalibration *cal)
{
    if (!cal)
        return;
    for (unsigned i = 0; i < 4; ++i) {
        int32_t low = cal->low[i], high = cal->high[i];
        if (low <= high) {
            if (high - low > 4000) {
                low += 2000;
                high -= 2000;
            }
            cal->minimum[i] = low;
            cal->maximum[i] = high;
            if (!cal->centered[i])
                cal->center[i] = cal->saved[i];
        }
    }
    cal->calibrating = 0;
    reset_windows(cal);
    cal->elapsed[0] = cal->elapsed[1] = 0;
}

void stick_cancel(StickCalibration *cal)
{
    if (!cal || !cal->calibrating)
        return;
    memcpy(cal->center, cal->saved, sizeof cal->center);
    cal->calibrating = 0;
    reset_windows(cal);
}

void stick_centered(const StickCalibration *cal, uint8_t *centered)
{
    if (!cal || !centered)
        return;
    for (unsigned i = 0; i < 4; ++i)
        centered[i] = cal->centered[i];
}

void stick_auto_center(StickCalibration *cal, uint8_t enabled)
{
    if (!cal)
        return;
    enabled = enabled != 0;
    if (cal->auto_center != enabled) {
        reset_windows(cal);
        cal->auto_center = enabled;
    }
}

void stick_center_mask(StickCalibration *cal, uint8_t mask)
{
    if (!cal)
        return;
    mask &= 3;
    uint8_t changed = cal->disabled ^ mask;
    for (uint8_t stick = 0; stick < 2; ++stick) {
        if (changed & (1u << stick)) {
            for (unsigned axis = 0; axis < 2; ++axis)
                reset_axis(&cal->axis[stick * 2 + axis], cal->window);
        }
    }
    cal->disabled = mask;
}

void trigger_load(StickCalibration *cal, uint16_t lt_min, uint16_t lt_max,
                  uint16_t rt_min, uint16_t rt_max)
{
    if (!cal)
        return;
    cal->lt_min = lt_min;
    cal->lt_max = lt_max;
    cal->rt_min = rt_min;
    cal->rt_max = rt_max;
}

void trigger_limits(const StickCalibration *cal, uint16_t *lt_min, uint16_t *lt_max,
                    uint16_t *rt_min, uint16_t *rt_max)
{
    if (!cal)
        return;
    if (lt_min)
        *lt_min = cal->lt_min;
    if (lt_max)
        *lt_max = cal->lt_max;
    if (rt_min)
        *rt_min = cal->rt_min;
    if (rt_max)
        *rt_max = cal->rt_max;
}

void stick_limits(const StickCalibration *cal, int32_t *minimum, int32_t *maximum,
                  int32_t *center, int32_t *low, int32_t *high)
{
    if (!cal)
        return;
    for (unsigned i = 0; i < 4; ++i) {
        if (minimum)
            minimum[i] = cal->minimum[i];
        if (maximum)
            maximum[i] = cal->maximum[i];
        if (center)
            center[i] = cal->center[i];
        if (low)
            low[i] = cal->low[i];
        if (high)
            high[i] = cal->high[i];
    }
}

void stick_apply_radius(uint8_t left, uint8_t right, int16_t *axes)
{
    if (!axes)
        return;
    if (left)
        correct_radius(0, axes, axes + 1);
    if (right)
        correct_radius(1, axes + 2, axes + 3);
}
