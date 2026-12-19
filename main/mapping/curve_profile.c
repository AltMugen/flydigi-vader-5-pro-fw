#include "curves.h"
#include <string.h>

/* Look for a deviation from the linear response. Each endpoint occupies
 * one little-endian word. Branch weights reproduce the vendor block order. */
static inline uint8_t custom_curve(const Curve *curve, uint16_t xmax, uint16_t ymax)
{
    uint32_t start, end;
    memcpy(&start, &curve->start, sizeof start);
    memcpy(&end, &curve->end, sizeof end);
    if (__builtin_expect_with_probability(curve->count != 0, 1, 0.49) || start != 0
        || __builtin_expect_with_probability(end != (xmax | (uint32_t)ymax << 16), 1, 0.6))
        return 1;
    return 0;
}

static inline _Bool linear_endpoints(const Curve8 *curve)
{
    uint32_t endpoints;
    memcpy(&endpoints, curve, sizeof endpoints);
    return endpoints == 0xffff0000u;
}

static inline _Bool custom_feedback(const Curve8 *curve)
{
    if (__builtin_expect_with_probability(curve->count == 0, 1, 0.5) && linear_endpoints(curve))
        return 0;
    return 1;
}

typedef struct {
    uint32_t keys;
    uint8_t slots, custom;
} MotionIndex;

void index_curves(void)
{
    MotionIndex gates = {0};
    CurveIndex index = {0};
    unsigned enabled_axes = 0;

    if (curves.left.options.enabled) {
        enabled_axes |= 1;
        if (custom_curve(&curves.left.curve, INT16_MAX, INT16_MAX))
            index.custom_axes |= 1;
    }
    if (curves.right.options.enabled) {
        enabled_axes |= 2;
        if (custom_curve(&curves.right.curve, INT16_MAX, INT16_MAX))
            index.custom_axes |= 2;
    }
    if (curves.lt.enabled) {
        enabled_axes |= 4;
        if (custom_curve(&curves.lt.curve, 1023, 1023))
            index.custom_axes |= 4;
    }
    if (__builtin_expect_with_probability(curves.rt.enabled != 0, 1, 0.35)) {
        enabled_axes |= 8;
        if (custom_curve(&curves.rt.curve, 1023, 1023))
            index.custom_axes |= 8;
    }

    const GyroCurve *gyro = &curves.gyro;
    index.options.target = gyro->options.target;
    index.options.axis_x = gyro->options.axis_x;
    index.options.axis_y = gyro->options.axis_y;
    index.options.margin = gyro->options.margin;
    if (gyro->enabled) {
        index.motion = 1;
        if (gyro->options.target) {
            /* A key can control several slots. Retain both masks. */
            uint32_t keys = 0;
            for (unsigned i = 0; i < 4; ++i) {
                uint8_t key = gyro->keys[i].key;
                if (key < 32) {
                    keys |= 1u << key;
                    gates.slots |= 1u << i;
                }
            }
            gates.keys = keys;
            gates.custom = custom_curve(&gyro->curve, 255 << 4, 255 << 7);
        }
    }

    index.keys = gates.keys;
    index.slots = gates.slots;
    index.custom_motion = gates.custom;

    /* The local motors are always enabled. Bits 2 and 3 are the grips. */
    const FeedbackCurves *feedback = &curves.feedback;
    index.motors = 3;
    if (custom_feedback(&feedback->local_left))
        index.custom_motors |= 1;
    if (custom_feedback(&feedback->local_right))
        index.custom_motors |= 2;
    if (feedback->left.enabled) {
        index.motors |= 4;
        if (custom_feedback(&feedback->left.curve))
            index.custom_motors |= 4;
    }
    if (__builtin_expect_with_probability(feedback->right.enabled != 0, 1, 0.8)) {
        index.motors |= 8;
        if (custom_feedback(&feedback->right.curve))
            index.custom_motors |= 8;
    }

    index.axes = enabled_axes;
    if (enabled_axes)
        index.flags |= 1;
    if (index.custom_axes)
        index.flags |= 2;
    if (index.keys)
        index.flags |= 4;
    if (index.custom_motion)
        index.flags |= 8;
    if (index.motors)
        index.flags |= 16;
    if (index.custom_motors)
        index.flags |= 32;

    curve_index = index;
}
