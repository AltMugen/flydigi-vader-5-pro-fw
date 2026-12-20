#include "mapping/curve_profile.h"
#include "mapping/curves.h"
#include <stdbool.h>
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

typedef struct {
    uint32_t keys;
    uint8_t slots, custom;
} MotionIndex;

static inline unsigned index_axes(CurveIndex *index)
{
    unsigned axes = 0;

    if (curves.left.options.enabled) {
        axes |= 1;
        if (!curve_is_linear(&curves.left.curve, STICK_LEVEL_FULL, STICK_LEVEL_FULL))
            index->custom_axes |= 1;
    }
    if (curves.right.options.enabled) {
        axes |= 2;
        if (!curve_is_linear(&curves.right.curve, STICK_LEVEL_FULL, STICK_LEVEL_FULL))
            index->custom_axes |= 2;
    }
    if (curves.lt.enabled) {
        axes |= 4;
        if (!curve_is_linear(&curves.lt.curve, TRIGGER_LEVEL_FULL, TRIGGER_LEVEL_FULL))
            index->custom_axes |= 4;
    }
    if (curves.rt.enabled) {
        unsigned active = axes | 8;
        if (!curve_is_linear(&curves.rt.curve, TRIGGER_LEVEL_FULL, TRIGGER_LEVEL_FULL))
            index->custom_axes |= 8;
        return active;
    }
    return axes;
}

static inline void index_grips(CurveIndex *index, const FeedbackCurves *feedback)
{
    if (feedback->left.enabled) {
        index->motors |= 4;
        if (!curve8_is_linear(&feedback->left.curve))
            index->custom_motors |= 4;
    }

    if (!feedback->right.enabled)
        return;
    index->motors |= 8;
    if (!curve8_is_linear(&feedback->right.curve))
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
            gates.custom = !curve_is_linear(&gyro->curve, MOTION_RATE_FULL, MOTION_LEVEL_FULL);
        }
    }

    index.keys = gates.keys;
    index.slots = gates.slots;
    index.custom_motion = gates.custom;

    /* The local motors are always enabled. Bits 2 and 3 are the grips. */
    const FeedbackCurves *feedback = &curves.feedback;
    index.motors = 3;
    if (!curve8_is_linear(&feedback->local_left))
        index.custom_motors |= 1;
    if (!curve8_is_linear(&feedback->local_right))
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

/* A curve takes eleven bytes of a record: the two endpoints, the count and
 * the points. read_curve() uses the first nine. */
enum {
    CURVE_BYTES = 11,
    STICK_RECORD_SIZE = CURVE_BYTES + 1,    /* the curve, then the flags */
    TRIGGER_RECORD_SIZE = CURVE_BYTES,      /* the curve alone */
    FEEDBACK_RECORD_SIZE = 1 + CURVE_BYTES, /* the flags, then the curve */
    /* The motion record grew three times. The shortest has a single gate,
     * and longer ones add three more gates, the axis selectors and then the
     * margin of the mouse filter. */
    MOTION_ONE_KEY_SIZE = 15,
    MOTION_KEYS_SIZE = 21,
    MOTION_AXES_SIZE = 23,
    MOTION_MARGIN_SIZE = 24
};

/* Where the fields that follow the curve sit in a stick and a motion record. */
enum {
    RECORD_FLAGS = CURVE_BYTES,
    MOTION_TARGET = 12,
    MOTION_GATES = 13, /* a mode and a key for each */
    MOTION_AXIS_X = 21,
    MOTION_AXIS_Y = 22,
    MOTION_MARGIN = 23
};

enum { FLAG_INVERT_X = 1, FLAG_INVERT_Y = 2, FLAG_CLAMP = 4 };
enum { GRIP_ENABLED = 1 };

/* The highest target and axis selector a motion record may name. */
enum { MOTION_SELECTOR_MAX = 3 };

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

/* What a scan of the records has found so far. The sticks and the motion
 * curve stay in profile bytes until they are known to be valid, because the
 * profile holds them expanded. */
typedef struct {
    CurveProfile profile;
    StickRecord left, right;
    MotionRecord motion;
    bool have_left, have_right, have_motion;
} CurveLoad;

/* Only motion has a variable size. */
static bool valid_record_length(unsigned tag, uint8_t length)
{
    static const uint8_t lengths[] = {
        [CURVE_LEFT_STICK] = STICK_RECORD_SIZE,    [CURVE_RIGHT_STICK] = STICK_RECORD_SIZE,
        [CURVE_LT] = TRIGGER_RECORD_SIZE,          [CURVE_RT] = TRIGGER_RECORD_SIZE,
        [CURVE_LOCAL_LEFT] = FEEDBACK_RECORD_SIZE, [CURVE_LOCAL_RIGHT] = FEEDBACK_RECORD_SIZE,
        [CURVE_GRIP_LEFT] = FEEDBACK_RECORD_SIZE,  [CURVE_GRIP_RIGHT] = FEEDBACK_RECORD_SIZE,
    };

    if (tag > CURVE_GRIP_RIGHT)
        return false;
    if (tag == CURVE_MOTION)
        return length == MOTION_ONE_KEY_SIZE || length == MOTION_KEYS_SIZE ||
               length == MOTION_AXES_SIZE || length == MOTION_MARGIN_SIZE;
    return length == lengths[tag];
}

/* A record of zeros is an empty slot and leaves what was there. */
static bool has_data(const uint8_t *data, unsigned length)
{
    for (unsigned i = 0; i < length; ++i)
        if (data[i])
            return true;
    return false;
}

static void load_stick(const uint8_t *record, StickRecord *stick, bool *have)
{
    if (!has_data(record, STICK_RECORD_SIZE))
        return;

    uint8_t flags = record[RECORD_FLAGS];
    read_curve(record, &stick->curve);
    stick->options.invert_x = (flags & FLAG_INVERT_X) != 0;
    stick->options.invert_y = (flags & FLAG_INVERT_Y) != 0;
    stick->options.clamp = (flags & FLAG_CLAMP) != 0;
    stick->options.enabled = 1;
    *have = true;
}

static void load_trigger(const uint8_t *record, TriggerCurve *trigger)
{
    if (has_data(record, TRIGGER_RECORD_SIZE)) {
        read_curve(record, &trigger->raw);
        trigger->enabled = 1;
    }
}

static uint8_t motion_selector(uint8_t value, uint8_t fallback)
{
    return value <= MOTION_SELECTOR_MAX ? value : fallback;
}

/* A field the record is too short to carry keeps the value it had. */
static void load_motion(const uint8_t *record, uint8_t length, MotionRecord *motion, bool *have)
{
    if (!has_data(record, length))
        return;

    uint8_t flags = record[RECORD_FLAGS];
    read_curve(record, &motion->curve);
    motion->invert.x = (flags & FLAG_INVERT_X) != 0;
    motion->invert.y = (flags & FLAG_INVERT_Y) != 0;
    motion->options.target = motion_selector(record[MOTION_TARGET], 0);
    motion->options.axis_x = 1;
    motion->options.axis_y = 2;

    unsigned gates = length >= MOTION_KEYS_SIZE ? 4 : 1;
    for (unsigned i = 0; i < 4; ++i) {
        if (i < gates) {
            motion->keys[i].mode = record[MOTION_GATES + 2 * i];
            motion->keys[i].key = record[MOTION_GATES + 2 * i + 1];
        } else {
            motion->keys[i].mode = 0;
            motion->keys[i].key = UINT8_MAX;
        }
    }
    if (length >= MOTION_AXES_SIZE) {
        motion->options.axis_x = motion_selector(record[MOTION_AXIS_X], 1);
        motion->options.axis_y = motion_selector(record[MOTION_AXIS_Y], 2);
    }
    if (length >= MOTION_MARGIN_SIZE)
        motion->options.margin = record[MOTION_MARGIN];
    motion->enabled = 1;
    *have = true;
}

/* The curve of a local motor. Its flags byte is not used. */
static void load_local(const uint8_t *record, Curve8 *curve)
{
    if (has_data(record + 1, CURVE_BYTES))
        read_curve(record + 1, curve);
}

static void load_grip(const uint8_t *record, GripCurve *grip)
{
    if (has_data(record + 1, CURVE_BYTES)) {
        uint8_t flags = record[0];
        read_curve(record + 1, &grip->curve);
        grip->enabled = flags & GRIP_ENABLED;
    }
}

static void load_record(CurveLoad *load, unsigned tag, const uint8_t *record, uint8_t length)
{
    CurveProfile *profile = &load->profile;

    switch (tag) {
        case CURVE_LEFT_STICK:
            load_stick(record, &load->left, &load->have_left);
            break;
        case CURVE_RIGHT_STICK:
            load_stick(record, &load->right, &load->have_right);
            break;
        case CURVE_LT:
            load_trigger(record, &profile->lt);
            break;
        case CURVE_RT:
            load_trigger(record, &profile->rt);
            break;
        case CURVE_MOTION:
            load_motion(record, length, &load->motion, &load->have_motion);
            break;
        case CURVE_LOCAL_LEFT:
            load_local(record, &profile->feedback.local_left);
            break;
        case CURVE_LOCAL_RIGHT:
            load_local(record, &profile->feedback.local_right);
            break;
        case CURVE_GRIP_LEFT:
            load_grip(record, &profile->feedback.left);
            break;
        case CURVE_GRIP_RIGHT:
            load_grip(record, &profile->feedback.right);
            break;
        default:
            break;
    }
}

/* Each record is a tag, the size of its payload and the payload. Skip
 * unknown tags and payloads of the wrong size. A truncated record ends the
 * scan without discarding the valid records that preceded it. */
static void scan_records(CurveLoad *load, const uint8_t *data, uint32_t offset, uint32_t size)
{
    while (offset < size && offset + 2 <= size) {
        unsigned tag = data[offset++];
        uint8_t length = data[offset++];
        if (tag == UINT8_MAX || offset + length > size)
            break;

        if (valid_record_length(tag, length))
            load_record(load, tag, data + offset, length);
        offset += length;
    }
}

/* A stick or motion record with a bad curve leaves the default in place. */
static void accept_records(CurveLoad *load)
{
    CurveProfile *profile = &load->profile;
    const MotionRecord *motion = &load->motion;

    if (load->have_left && valid_curve(&load->left.curve)) {
        expand_stick_curve(&load->left.curve, &profile->left.curve);
        profile->left.options = load->left.options;
    }
    if (load->have_right && valid_curve(&load->right.curve)) {
        expand_stick_curve(&load->right.curve, &profile->right.curve);
        profile->right.options = load->right.options;
    }
    if (load->have_motion && valid_curve(&motion->curve)) {
        setup_motion_curve(&motion->curve, &profile->gyro.curve, motion->options.target);
        profile->gyro.invert = motion->invert;
        memcpy(&profile->gyro.options, &motion->options, sizeof motion->options);
        for (int i = 0; i < 4; ++i)
            profile->gyro.keys[i] = motion->keys[i];
        profile->gyro.enabled = motion->enabled;
    }
}

/* The triggers and the motors were read straight into the profile. Restore
 * the default for each invalid curve independently. */
static void restore_invalid(CurveProfile *profile)
{
    if (!valid_curve(&profile->lt.raw))
        init_lt_curve(&profile->lt);
    if (!valid_curve(&profile->rt.raw))
        init_rt_curve(&profile->rt);
    if (!valid_curve(&profile->feedback.local_left))
        init_local_left(&profile->feedback);
    if (!valid_curve(&profile->feedback.local_right))
        init_local_right(&profile->feedback);
    if (!valid_curve(&profile->feedback.left.curve))
        init_grip_left(&profile->feedback);
    if (!valid_curve(&profile->feedback.right.curve))
        init_grip_right(&profile->feedback);
}

static void finish_curves(CurveProfile *profile)
{
    calc_slopes8(&profile->lt.raw);
    calc_slopes8(&profile->rt.raw);
    expand_trigger_curve(&profile->lt.raw, &profile->lt.curve);
    expand_trigger_curve(&profile->rt.raw, &profile->rt.curve);
    calc_slopes8(&profile->feedback.local_left);
    calc_slopes8(&profile->feedback.local_right);
    calc_slopes8(&profile->feedback.left.curve);
    calc_slopes8(&profile->feedback.right.curve);
}

int load_curves(const uint8_t *data, uint32_t offset, uint32_t size)
{
    if (!data || offset >= size)
        return 0;

    CurveLoad load = {
        .motion = {.options = {.axis_x = 1, .axis_y = 2, .margin = 32},
                   .keys = {{0, UINT8_MAX}, {0, UINT8_MAX}, {0, UINT8_MAX}, {0, UINT8_MAX}}}};
    default_curves(&load.profile);

    scan_records(&load, data, offset, size);
    accept_records(&load);
    restore_invalid(&load.profile);
    finish_curves(&load.profile);

    curves = load.profile;
    index_curves();
    return 1;
}
