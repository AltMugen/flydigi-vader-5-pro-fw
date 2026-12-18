#include "curve.h"

uint16_t ram_eval_curve(uint16_t value, const Curve *curve, int clamp)
{
    if (value < curve->start.x)
        return curve->start.y;
    if (clamp && value >= curve->end.x)
        return curve->end.y;

    uint16_t x[4] = {curve->start.x, curve->end.x};
    uint16_t y[4] = {curve->start.y, curve->end.y};
    uint8_t count = 2;
    if (curve->count) {
        x[1] = curve->points[0].x;
        y[1] = curve->points[0].y;
        x[2] = curve->end.x;
        y[2] = curve->end.y;
        count = 3;
        if (curve->count > 1) {
            x[2] = curve->points[1].x;
            y[2] = curve->points[1].y;
            x[3] = curve->end.x;
            y[3] = curve->end.y;
            count = 4;
        }
    }

    uint8_t i = 1;
    while (i < count && value >= x[i])
        ++i;
    --i;
    if (value == x[i])
        return y[i];
    if (i >= (uint8_t)(count - 1)) {
        /* Extrapolate past the last point using the last nonvertical segment. */
        uint8_t last = count - 1;
        i = last - 1;
        while (i && x[last] == x[i]) {
            last = i;
            --i;
        }
    }
    int32_t delta = value - x[i];
    int32_t result = y[i] + (((int64_t)delta * curve->slope[i]) >> 16);
    if (result < 0)
        return 0;
    if (result > UINT16_MAX)
        return UINT16_MAX;
    return result;
}
