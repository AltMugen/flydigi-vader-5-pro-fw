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
        int32_t range = magnitude_between(cal->limits.maximum[axis], cal->limits.minimum[axis]);
        int32_t radius = range * 5 >> 5;
        if (radius <= 0)
            return 0;
        int32_t distance = magnitude_between(value, cal->limits.center[axis]);
        return distance < radius;
    }
    return 0;
}

void stick_init(StickCalibration *cal)
{
    if (!cal)
        return;
    memset(cal, 0, sizeof *cal);
    cal->tracker.window = 2500;
    cal->tracker.tolerance = 80;
    cal->default_range = 6000;
    cal->tracker.auto_center = 1;
    for (unsigned i = 0; i < 4; ++i) {
        cal->tracker.axis[i].remaining = cal->tracker.window;
        cal->run.low[i] = INT32_MAX;
        cal->run.high[i] = INT32_MIN;
    }
    for (unsigned i = 0; i < ARRAY_SIZE(default_limits); ++i) {
        cal->limits.minimum[i] = default_limits[i].minimum;
        cal->limits.maximum[i] = default_limits[i].maximum;
        cal->limits.center[i] = default_limits[i].center;
    }
    cal->trigger[LEFT].minimum = DEFAULT_LT_MIN;
    cal->trigger[LEFT].maximum = DEFAULT_LT_MAX;
    cal->trigger[RIGHT].minimum = DEFAULT_RT_MIN;
    cal->trigger[RIGHT].maximum = DEFAULT_RT_MAX;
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
            cal->limits.minimum[i] = minimum[i];
            cal->limits.maximum[i] = maximum[i];
            cal->limits.center[i] = center[i];
        }
    }
    reset_windows(&cal->tracker);
    rebound_init(&cal->rebound);
    memset(cal->previous, 0, sizeof cal->previous);
}

void stick_begin(StickCalibration *cal)
{
    if (!cal)
        return;
    cal->run.active = 1;
    for (unsigned i = 0; i < 4; ++i) {
        cal->run.low[i] = INT32_MAX;
        cal->run.high[i] = INT32_MIN;
        cal->run.saved[i] = cal->limits.center[i];
        cal->run.centered[i] = 0;
    }
    reset_windows(&cal->tracker);
}

void stick_finish(StickCalibration *cal)
{
    if (!cal)
        return;
    for (unsigned i = 0; i < 4; ++i) {
        int32_t low = cal->run.low[i], high = cal->run.high[i];
        if (low <= high) {
            if (high - low > 4000) {
                low += 2000;
                high -= 2000;
            }
            cal->limits.minimum[i] = low;
            cal->limits.maximum[i] = high;
            if (!cal->run.centered[i])
                cal->limits.center[i] = cal->run.saved[i];
        }
    }
    cal->run.active = 0;
    reset_windows(&cal->tracker);
    memset(cal->previous, 0, sizeof cal->previous);
}

void stick_cancel(StickCalibration *cal)
{
    if (!cal || !cal->run.active)
        return;
    memcpy(cal->limits.center, cal->run.saved, sizeof cal->limits.center);
    cal->run.active = 0;
    reset_windows(&cal->tracker);
}

void stick_centered(const StickCalibration *cal, uint8_t *centered)
{
    if (!cal || !centered)
        return;
    for (unsigned i = 0; i < 4; ++i)
        centered[i] = cal->run.centered[i];
}

void stick_auto_center(StickCalibration *cal, uint8_t enabled)
{
    if (!cal)
        return;
    enabled = enabled != 0;
    if (cal->tracker.auto_center != enabled) {
        reset_windows(&cal->tracker);
        cal->tracker.auto_center = enabled;
    }
}

void stick_center_mask(StickCalibration *cal, uint8_t mask)
{
    if (!cal)
        return;
    mask &= 3;
    uint8_t changed = cal->tracker.disabled ^ mask;
    for (uint8_t stick = 0; stick < 2; ++stick) {
        if (changed & (1u << stick)) {
            for (unsigned axis = 0; axis < 2; ++axis)
                reset_axis(&cal->tracker.axis[stick * 2 + axis], cal->tracker.window);
        }
    }
    cal->tracker.disabled = mask;
}

void trigger_load(StickCalibration *cal, uint16_t lt_min, uint16_t lt_max, uint16_t rt_min,
                  uint16_t rt_max)
{
    if (!cal)
        return;
    cal->trigger[LEFT].minimum = lt_min;
    cal->trigger[LEFT].maximum = lt_max;
    cal->trigger[RIGHT].minimum = rt_min;
    cal->trigger[RIGHT].maximum = rt_max;
}

void trigger_limits(const StickCalibration *cal, uint16_t *lt_min, uint16_t *lt_max,
                    uint16_t *rt_min, uint16_t *rt_max)
{
    if (!cal)
        return;
    if (lt_min)
        *lt_min = cal->trigger[LEFT].minimum;
    if (lt_max)
        *lt_max = cal->trigger[LEFT].maximum;
    if (rt_min)
        *rt_min = cal->trigger[RIGHT].minimum;
    if (rt_max)
        *rt_max = cal->trigger[RIGHT].maximum;
}

void stick_limits(const StickCalibration *cal, int32_t *minimum, int32_t *maximum, int32_t *center,
                  int32_t *low, int32_t *high)
{
    if (!cal)
        return;
    for (unsigned i = 0; i < 4; ++i) {
        if (minimum)
            minimum[i] = cal->limits.minimum[i];
        if (maximum)
            maximum[i] = cal->limits.maximum[i];
        if (center)
            center[i] = cal->limits.center[i];
        if (low)
            low[i] = cal->run.low[i];
        if (high)
            high[i] = cal->run.high[i];
    }
}
