#include "mapping/curve.h"
#include "base/ram_code.h"

/* eval_curve() and eval_feedback() run from SRAM, so what they share with the
 * code in flash has to be inlined into them. */
#define INLINE static inline __attribute__((always_inline))

/* Lists the nodes of a curve in order: the start, the interior points, the
 * end. A curve holds two interior points, whatever its count says. Returns
 * the number of nodes. */
INLINE uint8_t curve_points(const Curve *curve, uint16_t *x, uint16_t *y)
{
    uint8_t points = curve->count > CURVE_POINTS_MAX ? CURVE_POINTS_MAX : curve->count;

    x[0] = curve->start.x;
    y[0] = curve->start.y;
    for (uint8_t i = 0; i < points; ++i) {
        x[i + 1] = curve->points[i].x;
        y[i + 1] = curve->points[i].y;
    }
    x[points + 1] = curve->end.x;
    y[points + 1] = curve->end.y;
    return points + 2;
}

/* The same for a curve in profile bytes. */
INLINE uint8_t curve_points8(const Curve8 *curve, uint8_t *x, uint8_t *y)
{
    uint8_t points = curve->count > CURVE_POINTS_MAX ? CURVE_POINTS_MAX : curve->count;

    x[0] = curve->start.x;
    y[0] = curve->start.y;
    for (uint8_t i = 0; i < points; ++i) {
        x[i + 1] = curve->points[i].x;
        y[i + 1] = curve->points[i].y;
    }
    x[points + 1] = curve->end.x;
    y[points + 1] = curve->end.y;
    return points + 2;
}

/* Each intermediate point adds one segment. Repeated x values have zero
 * slope. Expanded coordinates need a 64-bit numerator for the Q16 ratio. */
void calc_slopes8(Curve8 *curve)
{
    if (!curve)
        return;

    uint8_t x[CURVE_NODES_MAX], y[CURVE_NODES_MAX];
    uint8_t count = curve_points8(curve, x, y);

    for (uint8_t i = 0; i < (uint8_t)(count - 1); ++i) {
        int32_t dx = x[i + 1] - x[i];
        int32_t dy = y[i + 1] - y[i];
        curve->slope[i] = dx ? dy * 65536 / dx : 0;
    }
    for (uint8_t i = (uint8_t)(count - 1); i < CURVE_SEGMENTS_MAX; ++i)
        curve->slope[i] = 0;
}

void calc_slopes(Curve *curve)
{
    if (!curve)
        return;

    uint16_t x[CURVE_NODES_MAX], y[CURVE_NODES_MAX];
    uint8_t count = curve_points(curve, x, y);

    for (uint8_t i = 0; i < (uint8_t)(count - 1); ++i) {
        int32_t dx = x[i + 1] - x[i];
        int32_t dy = y[i + 1] - y[i];
        curve->slope[i] = dx ? (int32_t)((int64_t)dy * 65536 / dx) : 0;
    }
    for (uint8_t i = (uint8_t)(count - 1); i < CURVE_SEGMENTS_MAX; ++i)
        curve->slope[i] = 0;
}

static inline uint16_t stick_level(uint8_t value)
{
    return value == UINT8_MAX ? INT16_MAX : value << 7;
}

static inline uint16_t trigger_level(uint8_t value)
{
    return value == UINT8_MAX ? 1023 : value << 2;
}

void expand_stick_curve(const Curve8 *raw, Curve *curve)
{
    curve->start.x = stick_level(raw->start.x);
    curve->start.y = raw->start.y << 7;
    curve->end.y = stick_level(raw->end.y);
    curve->count = raw->count;
    for (uint8_t i = 0; i < raw->count; ++i) {
        curve->points[i].x = stick_level(raw->points[i].x);
        curve->points[i].y = raw->points[i].y << 7;
    }
    curve->end.x = stick_level(raw->end.x);
    calc_slopes(curve);
}

void expand_trigger_curve(const Curve8 *raw, Curve *curve)
{
    curve->start.x = trigger_level(raw->start.x);
    curve->start.y = trigger_level(raw->start.y);
    curve->end.y = trigger_level(raw->end.y);
    curve->count = raw->count;
    for (uint8_t i = 0; i < raw->count; ++i) {
        curve->points[i].x = trigger_level(raw->points[i].x);
        curve->points[i].y = trigger_level(raw->points[i].y);
    }
    curve->end.x = trigger_level(raw->end.x);
    calc_slopes(curve);
}

void expand_motion_curve(const Curve8 *raw, Curve *curve)
{
    curve->start.x = raw->start.x << 4;
    curve->count = raw->count;

    unsigned count = raw->count > 2 ? 2 : raw->count;
    for (uint8_t i = 0; i < count; ++i)
        curve->points[i].x = raw->points[i].x << 4;
    curve->end.x = raw->end.x << 4;

    curve->start.y = raw->start.y << 7;
    curve->end.y = raw->end.y << 7;
    for (unsigned i = 0; i < count; ++i)
        curve->points[i].y = raw->points[i].y << 7;
    calc_slopes(curve);
}

static _Bool valid_motion_target(unsigned mode)
{
    if (mode < 1 || mode > 3)
        return 0;
    return 1;
}

void setup_motion_curve(const Curve8 *raw, Curve *curve, unsigned mode)
{
    if (valid_motion_target(mode))
        expand_motion_curve(raw, curve);
}

static inline uint8_t interpolate_feedback(const Curve8 *curve, uint8_t value)
{
    uint8_t x[CURVE_NODES_MAX], y[CURVE_NODES_MAX];
    uint8_t count = curve_points8(curve, x, y);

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

    uint16_t x[CURVE_NODES_MAX], y[CURVE_NODES_MAX];
    uint8_t count = curve_points(curve, x, y);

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
