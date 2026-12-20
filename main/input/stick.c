#include "stick.h"
#include "base/util.h"
#include <string.h>

/* What an uncalibrated controller starts from, in ADC counts: the factory
 * image's values, in the order LX, LY, RX, RY. A stored calibration replaces
 * them through stick_load() and trigger_load(). */
static const struct {
    int32_t minimum, maximum, center;
} default_limits[4] = {
    {6673, 16252, 11892},
    {5828, 17469, 11302},
    {6192, 16029, 11548},
    {7026, 18467, 11846},
};

enum {
    DEFAULT_LT_MIN = 7018,
    DEFAULT_LT_MAX = 21463,
    DEFAULT_RT_MIN = 7090,
    DEFAULT_RT_MAX = 21812
};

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
    for (unsigned i = 0; i < ARRAY_SIZE(default_limits); ++i) {
        cal->minimum[i] = default_limits[i].minimum;
        cal->maximum[i] = default_limits[i].maximum;
        cal->center[i] = default_limits[i].center;
    }
    cal->lt_min = DEFAULT_LT_MIN;
    cal->lt_max = DEFAULT_LT_MAX;
    cal->rt_min = DEFAULT_RT_MIN;
    cal->rt_max = DEFAULT_RT_MAX;
    rebound_init(&cal->rebound);
    cal->previous_state = UINT32_MAX;
}

void stick_load(StickCalibration *cal, const int32_t *minimum, const int32_t *maximum,
                const int32_t *center, uint8_t mask)
{
    if (!cal || !minimum || !maximum || !center)
        return;
    for (int i = 0; i < 4; ++i) {
        if (mask & (uint8_t)(1 << i)) {
            cal->minimum[i] = minimum[i];
            cal->maximum[i] = maximum[i];
            cal->center[i] = center[i];
        }
    }
    reset_windows(cal);
    rebound_init(&cal->rebound);
    memset(cal->previous, 0, sizeof cal->previous);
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
    memset(cal->previous, 0, sizeof cal->previous);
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

void trigger_load(StickCalibration *cal, uint16_t lt_min, uint16_t lt_max, uint16_t rt_min,
                  uint16_t rt_max)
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

void stick_limits(const StickCalibration *cal, int32_t *minimum, int32_t *maximum, int32_t *center,
                  int32_t *low, int32_t *high)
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
