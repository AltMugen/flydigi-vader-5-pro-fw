#include "curve.h"
#include "startup/ram_calls.h"

static inline uint8_t insert_control_points(uint8_t *x, uint8_t *y, const Curve8 *curve)
{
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

    return count;
}

static inline uint8_t interpolate_feedback(const Curve8 *curve, uint8_t value)
{
    uint8_t x[4] = {curve->start.x, curve->end.x, 0, 0};
    uint8_t y[4] = {curve->start.y, curve->end.y, 0, 0};
    uint8_t count = insert_control_points(x, y, curve);

    uint8_t i;
    for (i = 1; i < count; ++i) {
        if (value < x[i])
            break;
    }
    --i;
    if (value == x[i] || i >= (uint8_t)(count - 1))
        return y[i];

    int32_t delta = value - x[i];
    int32_t result = (int32_t)(y[i] + (((int64_t)delta * curve->slope[i]) >> 16));
    if (result < 0)
        return 0;
    if (result > UINT8_MAX)
        return UINT8_MAX;
    return result;
}

RAM_CODE uint8_t eval_feedback(uint8_t value, const Curve8 *curve)
{
    if (value < curve->start.x)
        return curve->start.y;
    if (value >= curve->end.x)
        return curve->end.y;

    return interpolate_feedback(curve, value);
}

RAM_CODE uint16_t eval_curve(uint16_t value, const Curve *curve, int clamp)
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
    int32_t result = (int32_t)(y[i] + (((int64_t)delta * curve->slope[i]) >> 16));
    if (result < 0)
        return 0;
    if (result > UINT16_MAX)
        return UINT16_MAX;
    return result;
}
