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

enum CurveTag {
    CURVE_LEFT_STICK = 1, CURVE_RIGHT_STICK,
    CURVE_LT, CURVE_RT, CURVE_MOTION,
    CURVE_LOCAL_LEFT, CURVE_LOCAL_RIGHT,
    CURVE_GRIP_LEFT, CURVE_GRIP_RIGHT
};

typedef struct {
    Curve8 curve;
    StickOptions options;
} StickRecord;

typedef struct {
    Curve8 curve;
    MotionInversion invert;
    MotionOptions options;
    MotionKey keys[4];
    _Bool enabled;
} MotionRecord;

static inline _Bool has_data(const uint8_t *data, unsigned length)
{
    for (unsigned i = 0; i < length; ++i)
        if (data[i])
            return 1;
    return 0;
}

static inline void read_stick(const uint8_t *data, uint32_t offset, StickRecord *stick)
{
    read_curve(data + offset, &stick->curve);
    stick->options.invert_x = data[offset + 11] & 1;
    stick->options.invert_y = (data[offset + 11] >> 1) & 1;
    stick->options.clamp = (data[offset + 11] >> 2) & 1;
    stick->options.enabled = 1;
}

/* The 15-byte motion record has a single gate. Longer records add three
 * more gates, axis selectors, then a mouse filter margin. */
static inline void read_motion(const uint8_t *data, uint32_t offset, unsigned length,
                               MotionRecord *motion)
{
    read_curve(data + offset, &motion->curve);
    motion->invert.x = data[offset + 11] & 1;
    motion->invert.y = (data[offset + 11] >> 1) & 1;
    motion->options.target = data[offset + 12] <= 3 ? data[offset + 12] : 0;
    motion->options.axis_x = 1;
    motion->options.axis_y = 2;
    if (__builtin_expect_with_probability(length >= 21, 1, 0.5)) {
        for (int i = 0; i < 4; ++i) {
            motion->keys[i].mode = data[offset + 13 + 2 * i];
            motion->keys[i].key = data[offset + 14 + 2 * i];
        }
        if (length >= 23) {
            motion->options.axis_x = data[offset + 21] <= 3 ? data[offset + 21] : 1;
            motion->options.axis_y = data[offset + 22] <= 3 ? data[offset + 22] : 2;
        }
        if (length >= 24)
            motion->options.margin = data[offset + 23];
    } else {
        motion->keys[0].mode = data[offset + 13];
        motion->keys[0].key = data[offset + 14];
        for (int i = 1; i < 4; ++i) {
            motion->keys[i].mode = 0;
            motion->keys[i].key = UINT8_MAX;
        }
    }
    motion->enabled = 1;
}

static inline _Bool valid_curve_length(uint8_t tag, uint8_t length, uint8_t expected)
{
    return tag == CURVE_MOTION
        ? length == 15 || length == 21 || length == 23 || length == 24
        : length == expected;
}

int load_curves(const uint8_t *data, uint32_t offset, uint32_t size)
{
    if (!data || offset >= size)
        return 0;

    CurveProfile profile = {0};
    default_curves(&profile);

    StickRecord left = {0}, right = {0};
    MotionRecord motion = {
        .options = {.axis_x = 1, .axis_y = 2, .margin = 32},
        .keys = {{0, UINT8_MAX}, {0, UINT8_MAX}, {0, UINT8_MAX}, {0, UINT8_MAX}}
    };

    unsigned have_left = 0, have_right = 0, have_motion = 0;

    const uint8_t lengths[] = {
        [CURVE_LEFT_STICK] = 12, [CURVE_RIGHT_STICK] = 12,
        [CURVE_LT] = 11, [CURVE_RT] = 11,
        [CURVE_LOCAL_LEFT] = 12, [CURVE_LOCAL_RIGHT] = 12,
        [CURVE_GRIP_LEFT] = 12, [CURVE_GRIP_RIGHT] = 12,
    };

    /* Skip unknown tags and empty payloads. A truncated record ends
     * the scan without discarding the valid records that preceded it. */
    while (offset < size && offset + 2 <= size) {
        unsigned tag = data[offset++];
        uint8_t length = data[offset++];
        if (tag == UINT8_MAX || offset + length > size)
            break;

        if (__builtin_expect_with_probability(tag < sizeof lengths, 1, 0.48)) {
            uint8_t expected = lengths[tag];
            if (valid_curve_length(tag, length, expected)) {
                switch (tag) {
                case CURVE_LEFT_STICK:
                    if (__builtin_expect_with_probability(has_data(data + offset, 12), 1, 0.5)) {
                        read_stick(data, offset, &left);
                        have_left = 1;
                    }
                    break;
                case CURVE_RIGHT_STICK:
                    if (__builtin_expect_with_probability(has_data(data + offset, 12), 1, 0.5)) {
                        read_stick(data, offset, &right);
                        have_right = 1;
                    }
                    break;
                case CURVE_LT:
                    if (has_data(data + offset, 11)) {
                        read_curve(data + offset, &profile.lt.raw);
                        profile.lt.enabled = 1;
                    }
                    break;
                case CURVE_RT:
                    if (has_data(data + offset, 11)) {
                        read_curve(data + offset, &profile.rt.raw);
                        profile.rt.enabled = 1;
                    }
                    break;
                case CURVE_MOTION:
                    /* The generic dispatch retains this guard even though
                     * valid_curve_length excludes empty motion records. */
                    if (__builtin_expect_with_probability(length == 0, 1, 0.05))
                        continue;
                    if (has_data(data + offset, length)) {
                        read_motion(data, offset, length, &motion);
                        have_motion = 1;
                    }
                    break;
                case CURVE_LOCAL_LEFT:
                    if (has_data(data + offset + 1, 11))
                        read_curve(data + offset + 1, &profile.feedback.local_left);
                    break;
                case CURVE_LOCAL_RIGHT:
                    if (has_data(data + offset + 1, 11))
                        read_curve(data + offset + 1, &profile.feedback.local_right);
                    break;
                case CURVE_GRIP_LEFT:
                    if (has_data(data + offset + 1, 11)) {
                        uint8_t flags = data[offset];
                        read_curve(data + offset + 1, &profile.feedback.left.curve);
                        profile.feedback.left.enabled = flags & 1;
                    }
                    break;
                case CURVE_GRIP_RIGHT:
                    if (has_data(data + offset + 1, 11)) {
                        uint8_t flags = data[offset];
                        read_curve(data + offset + 1, &profile.feedback.right.curve);
                        profile.feedback.right.enabled = flags & 1;
                    }
                    break;
                }
            }
        }
        offset += length;
    }

    if (__builtin_expect_with_probability(have_left != 0, 1, 0.5) && valid_curve(&left.curve)) {
        expand_stick_curve(&left.curve, &profile.left.curve);
        profile.left.options = left.options;
    }
    if (__builtin_expect_with_probability(have_right != 0, 1, 0.5) && valid_curve(&right.curve)) {
        expand_stick_curve(&right.curve, &profile.right.curve);
        profile.right.options = right.options;
    }
    if (__builtin_expect_with_probability(have_motion != 0, 1, 0.5) && valid_curve(&motion.curve)) {
        setup_motion_curve(&motion.curve, &profile.gyro.curve, motion.options.target);
        memcpy(&profile.gyro.invert, &motion.invert, sizeof motion.invert);
        memcpy(&profile.gyro.options, &motion.options, sizeof(motion.options));
        for (int i = 0; i < 4; ++i)
            profile.gyro.keys[i] = motion.keys[i];
        profile.gyro.enabled = motion.enabled;
    }

    /* The original checks each curve independently. Branch weights keep
     * the same fall-through paths and shared validation calls in GCC 12. */
    if (__builtin_expect_with_probability(!valid_curve(&profile.lt.raw), 1, 0.281))
        init_lt_curve(&profile.lt);
    if (__builtin_expect_with_probability(!valid_curve(&profile.rt.raw), 1, 0.28))
        init_rt_curve(&profile.rt);
    if (__builtin_expect_with_probability(!valid_curve(&profile.feedback.local_left), 1, 0.27))
        init_local_left(&profile.feedback);
    if (__builtin_expect_with_probability(!valid_curve(&profile.feedback.local_right), 1, 0.3))
        init_local_right(&profile.feedback);
    if (__builtin_expect_with_probability(!valid_curve(&profile.feedback.left.curve), 1, 0.31))
        init_grip_left(&profile.feedback);
    if (__builtin_expect_with_probability(!valid_curve(&profile.feedback.right.curve), 1, 0.29))
        init_grip_right(&profile.feedback);

    calc_slopes8(&profile.lt.raw);
    calc_slopes8(&profile.rt.raw);
    expand_trigger_curve(&profile.lt.raw, &profile.lt.curve);
    expand_trigger_curve(&profile.rt.raw, &profile.rt.curve);
    calc_slopes8(&profile.feedback.local_left);
    calc_slopes8(&profile.feedback.local_right);
    calc_slopes8(&profile.feedback.left.curve);
    calc_slopes8(&profile.feedback.right.curve);

    curves = profile;
    index_curves();
    return 1;
}
