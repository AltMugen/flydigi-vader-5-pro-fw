#include "input/axis_smoothing.h"
#include "base/ram_code.h"
#include <stdlib.h>
#include <string.h>

enum { Q15_ONE = 32768, Q15_MIN = 3277 };

static inline int32_t smooth(int32_t sample, int32_t previous)
{
    int64_t difference = (int64_t)sample - previous;
    difference = llabs(difference);
    int64_t weight;
    if (difference <= 40)
        weight = Q15_MIN;
    else if (difference >= 800)
        weight = Q15_ONE;
    else
        weight = Q15_MIN + (difference - 40) * (Q15_ONE - Q15_MIN) / 760;

    int64_t value = (weight * sample + (Q15_ONE - weight) * previous) >> 15;
    if (value > INT32_MAX)
        value = INT32_MAX;
    if (value < INT32_MIN)
        value = INT32_MIN;
    return (int32_t)value;
}

/* Initialize on the first sample. Small changes have a 10% weight, while
 * large movements pass through immediately so fast stick travel keeps up. */
RAM_CODE void filter_axes(const int32_t raw[6], AxisFilter *filter, uint32_t result[6])
{
    if (!filter->initialized) {
        for (uint8_t i = 0; i < 6; ++i)
            filter->value[i] = raw[i];
        filter->initialized = true;
    } else {
        for (uint8_t i = 0; i < 6; ++i)
            filter->value[i] = smooth(raw[i], filter->value[i]);
    }
    for (uint8_t i = 0; i < 6; ++i)
        result[i] = filter->value[i] < 0 ? 0 : filter->value[i];
}

void axis_filter_init(AxisFilter *filter)
{
    if (filter)
        memset(filter, 0, sizeof *filter);
}
