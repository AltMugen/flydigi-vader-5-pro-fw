#include "mapping/curve_profile.h"
#include "mapping/curves.h"
#include <string.h>

/* Interior points may share an x coordinate, but must stay in
 * order between the two endpoints. */
static _Bool valid_curve(const Curve8 *curve)
{
    uint8_t count = curve->count;
    if (count > 2 || curve->start.x >= curve->end.x)
        return 0;
    if (!count)
        return 1;

    uint8_t first = curve->points[0].x;
    if (first < curve->start.x || first > curve->end.x)
        return 0;
    if (count != 2)
        return 1;

    uint8_t second = curve->points[1].x;
    return second >= first && second <= curve->end.x;
}

static void read_curve(const uint8_t *data, Curve8 *curve)
{
    curve->start.x = data[0];
    curve->start.y = data[1];
    curve->end.x = data[2];
    curve->end.y = data[3];
    curve->count = data[4];
    if (curve->count > 2)
        curve->count = 2;
    for (uint8_t i = 0; i < 2 && i < curve->count; ++i) {
        curve->points[i].x = data[5 + i * 2];
        curve->points[i].y = data[6 + i * 2];
    }
}

/* A linear curve has no interior points and runs from the origin to
 * the full range of both axes. */
static inline uint8_t custom_curve(const Curve *curve, uint16_t xmax, uint16_t ymax)
{
    uint32_t start = curve->start.x | ((uint32_t)curve->start.y << 16);
    uint32_t end = curve->end.x | ((uint32_t)curve->end.y << 16);
    unsigned custom = 0;

    if (curve->count || start)
        return 1;
    if (end != (xmax | (uint32_t)ymax << 16))
        custom = 1;
    return custom;
}

static inline _Bool custom_feedback(const Curve8 *curve)
{
    if (curve->count == 0) {
        uint16_t start = curve->start.x | curve->start.y << 8;
        uint16_t end = curve->end.x | curve->end.y << 8;
        if ((start | (uint32_t)end << 16) == 0xffff0000u)
            return 0;
    }
    return 1;
}

typedef struct {
    uint32_t keys;
    uint8_t slots, custom;
} MotionIndex;

static inline unsigned index_axes(CurveIndex *index)
{
    unsigned axes = 0;

    if (curves.left.options.enabled) {
        axes |= 1;
        if (custom_curve(&curves.left.curve, INT16_MAX, INT16_MAX))
            index->custom_axes |= 1;
    }
    if (curves.right.options.enabled) {
        axes |= 2;
        if (custom_curve(&curves.right.curve, INT16_MAX, INT16_MAX))
            index->custom_axes |= 2;
    }
    if (curves.lt.enabled) {
        axes |= 4;
        if (custom_curve(&curves.lt.curve, 1023, 1023))
            index->custom_axes |= 4;
    }
    if (curves.rt.enabled) {
        unsigned active = axes | 8;
        if (custom_curve(&curves.rt.curve, 1023, 1023))
            index->custom_axes |= 8;
        return active;
    }
    return axes;
}

static inline void index_grips(CurveIndex *index, const FeedbackCurves *feedback)
{
    if (feedback->left.enabled) {
        index->motors |= 4;
        if (custom_feedback(&feedback->left.curve))
            index->custom_motors |= 4;
    }

    if (!feedback->right.enabled)
        return;
    index->motors |= 8;
    if (custom_feedback(&feedback->right.curve))
        index->custom_motors |= 8;
}

static inline uint8_t curve_flags(const CurveIndex *index)
{
    uint8_t flags = 0;

    if (index->axes)
        flags |= 1;
    if (index->custom_axes)
        flags |= 2;
    if (index->keys)
        flags |= 4;
    if (index->custom_motion)
        flags |= 8;
    if (index->motors)
        flags |= 16;
    if (index->custom_motors)
        return flags | 32;
    return flags;
}

void index_curves(void)
{
    MotionIndex gates = {0};
    CurveIndex index = {0};
    unsigned enabled_axes = index_axes(&index);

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
    index_grips(&index, feedback);

    index.axes = enabled_axes;
    index.flags = curve_flags(&index);

    curve_index = index;
}

enum CurveTag {
    CURVE_LEFT_STICK = 1,
    CURVE_RIGHT_STICK,
    CURVE_LT,
    CURVE_RT,
    CURVE_MOTION,
    CURVE_LOCAL_LEFT,
    CURVE_LOCAL_RIGHT,
    CURVE_GRIP_LEFT,
    CURVE_GRIP_RIGHT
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

typedef struct {
    unsigned length, expected;
    _Bool multi_key, has_axes, has_margin;
} CurveHeader;

/* The cursor already points at the payload. The preceding two bytes
 * give the tag and the payload size. Only motion has variable size. */
static inline void decode_header(const uint8_t *data, uint32_t payload, const uint8_t *lengths,
                                 CurveHeader *header)
{
    unsigned tag = data[payload - 2];
    unsigned length = data[payload - 1];

    *header = (CurveHeader){
        .length = length,
        .expected = lengths[tag],
        .multi_key = length >= 21,
        .has_axes = length >= 23,
        .has_margin = length >= 24,
    };
}

static inline uint8_t read_header(const uint8_t *data, uint32_t payload, const uint8_t *lengths,
                                  CurveHeader *header)
{
    unsigned tag = data[payload - 2];
    uint8_t result = UINT8_MAX;

    if (tag <= CURVE_GRIP_RIGHT) {
        decode_header(data, payload, lengths, header);
        result = 0;
    }
    return result;
}

static inline _Bool valid_curve_length(uint8_t tag, uint8_t length, uint8_t expected)
{
    return tag == CURVE_MOTION ? length == 15 || length == 21 || length == 23 || length == 24
                               : length == expected;
}

static inline const uint8_t *curve_payload(const uint8_t *data, const CurveHeader *header)
{
    if (!header->length)
        return NULL;
    return data;
}

static inline _Bool has_data(const uint8_t *data, unsigned length)
{
    for (unsigned i = 0; i < length; ++i)
        if (data[i])
            return 1;
    return 0;
}

static inline _Bool read_stick(const uint8_t *data, uint32_t offset, StickRecord *stick)
{
    if (!has_data(data + offset, 12))
        return 0;

    read_curve(data + offset, &stick->curve);
    stick->options.invert_x = data[offset + 11] & 1;
    stick->options.invert_y = (data[offset + 11] >> 1) & 1;
    stick->options.clamp = (data[offset + 11] >> 2) & 1;
    stick->options.enabled = 1;
    return 1;
}

/* The 15-byte motion record has a single gate. Longer records add three
 * more gates, axis selectors, then a mouse filter margin. */
static inline void read_motion(const uint8_t *data, uint32_t offset, const CurveHeader *header,
                               MotionRecord *motion)
{
    read_curve(data + offset, &motion->curve);
    motion->invert.x = data[offset + 11] & 1;
    motion->invert.y = (data[offset + 11] >> 1) & 1;
    motion->options.target = data[offset + 12] <= 3 ? data[offset + 12] : 0;
    motion->options.axis_x = 1;
    motion->options.axis_y = 2;
    if (header->multi_key) {
        for (int i = 0; i < 4; ++i) {
            motion->keys[i].mode = data[offset + 13 + 2 * i];
            motion->keys[i].key = data[offset + 14 + 2 * i];
        }
        if (header->has_axes) {
            motion->options.axis_x = data[offset + 21] <= 3 ? data[offset + 21] : 1;
            motion->options.axis_y = data[offset + 22] <= 3 ? data[offset + 22] : 2;
        }
        if (header->has_margin)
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

static inline void read_grip(const uint8_t *data, uint32_t offset, GripCurve *grip)
{
    if (has_data(data + offset + 1, 11)) {
        uint8_t flags = data[offset];
        read_curve(data + offset + 1, &grip->curve);
        grip->enabled = flags & 1;
    }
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
        .keys = {{0, UINT8_MAX}, {0, UINT8_MAX}, {0, UINT8_MAX}, {0, UINT8_MAX}}};

    _Bool have_left = 0, have_right = 0, have_motion = 0;

    const uint8_t lengths[] = {
        [CURVE_LEFT_STICK] = 12, [CURVE_RIGHT_STICK] = 12, [CURVE_LT] = 11,
        [CURVE_RT] = 11,         [CURVE_LOCAL_LEFT] = 12,  [CURVE_LOCAL_RIGHT] = 12,
        [CURVE_GRIP_LEFT] = 12,  [CURVE_GRIP_RIGHT] = 12,
    };
    CurveHeader header;

    /* Skip unknown tags and empty payloads. A truncated record ends
     * the scan without discarding the valid records that preceded it. */
    while (offset < size && offset + 2 <= size) {
        unsigned tag = data[offset++];
        uint8_t length = data[offset++];
        if (tag == UINT8_MAX || offset + length > size)
            break;

        if (read_header(data, offset, lengths, &header) == 0 &&
            valid_curve_length(tag, length, header.expected)) {
            switch (tag) {
                case CURVE_LEFT_STICK:
                    if (read_stick(data, offset, &left))
                        have_left = 1;
                    break;
                case CURVE_RIGHT_STICK:
                    if (read_stick(data, offset, &right))
                        have_right = 1;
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
                case CURVE_MOTION: {
                    const uint8_t *bytes = curve_payload(data + offset, &header);
                    if (!bytes)
                        continue;
                    if (has_data(bytes, header.length)) {
                        read_motion(data, offset, &header, &motion);
                        have_motion = 1;
                    }
                    break;
                }
                case CURVE_LOCAL_LEFT:
                    if (has_data(data + offset + 1, 11))
                        read_curve(data + offset + 1, &profile.feedback.local_left);
                    break;
                case CURVE_LOCAL_RIGHT:
                    if (has_data(data + offset + 1, 11))
                        read_curve(data + offset + 1, &profile.feedback.local_right);
                    break;
                case CURVE_GRIP_LEFT:
                    read_grip(data, offset, &profile.feedback.left);
                    break;
                case CURVE_GRIP_RIGHT:
                    read_grip(data, offset, &profile.feedback.right);
                    break;
                default:
                    break;
            }
        }
        offset += length;
    }

    if (have_left && valid_curve(&left.curve)) {
        expand_stick_curve(&left.curve, &profile.left.curve);
        profile.left.options = left.options;
    }
    if (have_right && valid_curve(&right.curve)) {
        expand_stick_curve(&right.curve, &profile.right.curve);
        profile.right.options = right.options;
    }
    if (have_motion && valid_curve(&motion.curve)) {
        setup_motion_curve(&motion.curve, &profile.gyro.curve, motion.options.target);
        profile.gyro.invert = motion.invert;
        memcpy(&profile.gyro.options, &motion.options, sizeof motion.options);
        for (int i = 0; i < 4; ++i)
            profile.gyro.keys[i] = motion.keys[i];
        profile.gyro.enabled = motion.enabled;
    }

    /* Restore defaults for each invalid curve independently. */
    if (!valid_curve(&profile.lt.raw))
        init_lt_curve(&profile.lt);
    if (!valid_curve(&profile.rt.raw))
        init_rt_curve(&profile.rt);
    if (!valid_curve(&profile.feedback.local_left))
        init_local_left(&profile.feedback);
    if (!valid_curve(&profile.feedback.local_right))
        init_local_right(&profile.feedback);
    if (!valid_curve(&profile.feedback.left.curve))
        init_grip_left(&profile.feedback);
    if (!valid_curve(&profile.feedback.right.curve))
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
