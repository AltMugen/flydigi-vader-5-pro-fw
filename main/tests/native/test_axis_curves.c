/* The curves of a profile from their records to a frame: the records and the
 * index made of them, the keys that gate the gyro, the axes and motors of one
 * sample, and the tilt mappings. */
#include "mapping/curve_profile.h"
#include "mapping/curves.h"
#include "mapping/pad_keys.h"
#include "mapping/tilt.h"
#include "mapping/tilt_load.h"
#include "mapping/transform.h"
#include "base/util.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The profile cache is linked but not used. */
uint16_t read_blob(uint8_t index, void *out, uint16_t capacity)
{
    (void)index, (void)out, (void)capacity;
    return 0;
}

bool write_blob(uint8_t index, const void *data, uint16_t size)
{
    (void)index, (void)data, (void)size;
    return true;
}

/* curves.c and tilt.c keep their state to themselves. These note what they
 * hand to the next module, and then let it run. */
static CurveIndex *live_index;
static CurveState *live_state;
static TiltMapping live_tilt;
static unsigned tilts_configured;

void __real_index_curves(const CurveProfile *profile, CurveIndex *result);
void __wrap_index_curves(const CurveProfile *profile, CurveIndex *result);
void __wrap_index_curves(const CurveProfile *profile, CurveIndex *result)
{
    live_index = result;
    __real_index_curves(profile, result);
}

void __real_transform_axes(const CurveProfile *curves, CurveState *state, FrameResult *out);
void __wrap_transform_axes(const CurveProfile *curves, CurveState *state, FrameResult *out);
void __wrap_transform_axes(const CurveProfile *curves, CurveState *state, FrameResult *out)
{
    assert(curves == curves_profile());
    live_state = state;
    __real_transform_axes(curves, state, out);
}

void __real_tilt_configure(const TiltMapping *mapping);
void __wrap_tilt_configure(const TiltMapping *mapping);
void __wrap_tilt_configure(const TiltMapping *mapping)
{
    live_tilt = *mapping;
    ++tilts_configured;
    __real_tilt_configure(mapping);
}

static MappingRuntime runtime;
static MappingInput input;
static FrameResult frame;

/* The profile that process_curves() reads, to set a case up in it. */
static CurveProfile *live_profile(void)
{
    return (CurveProfile *)curves_profile();
}

static void find_state(void)
{
    process_curves(&runtime, &input, &frame);
    assert(live_state);
}

static void check_default_gyro(void)
{
    GyroCurve gyro;
    memset(&gyro, 0x5a, sizeof gyro);
    init_gyro_curve(&gyro);
    assert(gyro.curve.start.x == 32 && gyro.curve.start.y == 0);
    assert(gyro.curve.end.x == 4080 && gyro.curve.end.y == 32640 && !gyro.curve.count);
    assert(gyro.curve.slope[0] == (int32_t)((INT64_C(32640) << 16) / (4080 - 32)));
    assert(!gyro.invert.x && !gyro.invert.y);
    assert(gyro.options.target == GYRO_TO_RIGHT && gyro.options.margin == 32);
    assert(gyro.options.axis_x == GYRO_AXIS_0 && gyro.options.axis_y == GYRO_AXIS_1);
    assert(!gyro.keys[0].mode && gyro.keys[0].key == PAD_M3);
    for (unsigned i = 1; i < GYRO_KEYS; ++i)
        assert(!gyro.keys[i].mode && gyro.keys[i].key == UINT8_MAX);
    assert(gyro.enabled);
}

/* Every default curve but the gyro's is the straight line of a trigger. */
static void check_default_trigger(void)
{
    TriggerCurve trigger;
    memset(&trigger, 0x5a, sizeof trigger);
    init_lt_curve(&trigger);
    assert(trigger.enabled && !trigger.raw.count && !trigger.curve.count);
    assert(trigger.raw.start.x == 0 && trigger.raw.start.y == 0);
    assert(trigger.raw.end.x == UINT8_MAX && trigger.raw.end.y == UINT8_MAX);
}

/* Enable bits select curves. Only a non-default endpoint or an extra knot sets
 * a custom bit. The two motors on the controller are always present. */
static void check_index_case(unsigned mask, bool enabled, unsigned target)
{
    CurveProfile profile;
    memset(&profile, 0, sizeof profile);
    bool *const flags[] = {&profile.left.options.enabled, &profile.right.options.enabled,
                           &profile.lt.enabled, &profile.rt.enabled};
    Curve *const axes[] = {&profile.left.curve, &profile.right.curve, &profile.lt.curve,
                           &profile.rt.curve};
    for (unsigned bit = 0; bit < 4; ++bit) {
        uint16_t full = bit < 2 ? 32767 : 1023;
        *flags[bit] = mask >> bit & 1;
        axes[bit]->start.x = bit == 1;
        axes[bit]->end = (Point){full, full - (bit == 2)};
        axes[bit]->count = bit == 3;
    }

    profile.gyro = (GyroCurve){
        .curve = {.end = {4080, 32640}, .count = mask & 1},
        .options = {target, 2, 1, 32},
        .keys = {{0, 31}, {1, 32}, {0, 0}, {1, 31}},
        .enabled = enabled,
    };

    /* Each motor departs from the straight line in another field. */
    Curve8 *const motors[] = {&profile.feedback.local_left, &profile.feedback.local_right,
                              &profile.feedback.left.curve, &profile.feedback.right.curve};
    uint8_t *const bends[] = {&motors[0]->start.y, &motors[1]->end.x, &motors[2]->end.y,
                              &motors[3]->count};
    for (unsigned bit = 0; bit < 4; ++bit) {
        motors[bit]->end = (Point8){255, 255};
        *bends[bit] ^= mask >> bit & 1;
    }
    profile.feedback.left.enabled = mask >> 2 & 1;
    profile.feedback.right.enabled = mask >> 3 & 1;

    CurveProfile before;
    memcpy(&before, &profile, sizeof before);
    CurveIndex index;
    memset(&index, 0x5a, sizeof index);
    index_curves(&profile, &index);
    assert(!memcmp(&before, &profile, sizeof before));

    bool active = enabled && target;
    unsigned custom_axes = mask & 14; /* the left stick has a straight line */
    assert(index.axes == mask && index.custom_axes == custom_axes);
    assert(index.motors == (3 | (mask & 12)) && index.custom_motors == mask);
    assert(index.gyro == enabled);
    assert(index.options.target == target && index.options.axis_x == 2);
    assert(index.options.axis_y == 1 && index.options.margin == 32);
    assert(index.keys == (active ? 0x80000001 : 0) && index.slots == (active ? 13 : 0));
    assert(index.custom_gyro == (active ? mask & 1 : 0));
    unsigned summary = 16 | (mask ? 1 | 32 : 0) | (custom_axes ? 2 : 0);
    if (active)
        summary |= 4 | (mask & 1) << 3;
    assert(index.flags == summary);
}

static void check_curve_index(void)
{
    for (unsigned mask = 0; mask < 16; ++mask) {
        check_index_case(mask, false, 2);
        check_index_case(mask, true, 0);
        check_index_case(mask, true, 2);
    }
    puts("Axis and motor masks, default endpoints, gyro gates and key indices passed");
}

/* Records put together byte by byte behind three bytes that are not theirs.
 * They are loaded from a heap block of their exact size, so the sanitizers
 * stop the test on any access outside it. */
enum { BEFORE_RECORDS = 3 };

typedef struct {
    uint8_t bytes[256];
    unsigned size;
} Records;

static void put(Records *records, const uint8_t *bytes, unsigned size)
{
    assert(records->size + size <= sizeof records->bytes);
    memcpy(records->bytes + records->size, bytes, size);
    records->size += size;
}

#define PUT(records, ...)                                                                          \
    do {                                                                                           \
        const uint8_t bytes_[] = {__VA_ARGS__};                                                    \
        put((records), bytes_, sizeof bytes_);                                                     \
    } while (0)

static void put_record(Records *records, unsigned tag, const uint8_t *payload, unsigned size)
{
    PUT(records, tag, size);
    put(records, payload, size);
}

static CurveProfile load(const Records *records)
{
    unsigned size = BEFORE_RECORDS + records->size;
    uint8_t *block = malloc(size);
    assert(block);
    memcpy(block, "hdr", BEFORE_RECORDS);
    memcpy(block + BEFORE_RECORDS, records->bytes, records->size);
    assert(load_curves(block, BEFORE_RECORDS, size));
    free(block);
    return *curves_profile();
}

static bool same_profile(const CurveProfile *a, const CurveProfile *b)
{
    return !memcmp(a, b, sizeof *a);
}

static const uint8_t raw_curve[11] = {4, 6, 240, 238, 2, 15, 39, 101, 210};

static void expect_raw(const Curve8 *curve)
{
    assert(curve->start.x == 4 && curve->start.y == 6);
    assert(curve->end.x == 240 && curve->end.y == 238 && curve->count == 2);
    assert(curve->points[0].x == 15 && curve->points[0].y == 39);
    assert(curve->points[1].x == 101 && curve->points[1].y == 210);
}

static void put_stick(Records *records, unsigned tag, uint8_t flags)
{
    PUT(records, tag, sizeof raw_curve + 1);
    put(records, raw_curve, sizeof raw_curve);
    PUT(records, flags);
}

/* The curve, both axes inverted, the target, four gates, the axes and the
 * margin. The format grew at the end, so its first bytes are older records. */
static const uint8_t motion[24] = {4, 6, 240, 238, 2, 15, 39, 101, 210, 0, 0, 3,
                                   1, 0, 5,   1,   6, 0,  7,  1,   8,   3, 2, 17};

static void check_motion_lengths(const CurveProfile *defaults)
{
    for (unsigned length = 0; length <= sizeof motion; ++length) {
        Records records = {0};
        put_record(&records, CURVE_MOTION, motion, length);
        CurveProfile profile = load(&records);
        if (length != 15 && length != 21 && length != 23 && length != 24) {
            assert(same_profile(&profile, defaults));
            continue;
        }
        const GyroCurve *gyro = &profile.gyro;
        assert(gyro->enabled && gyro->invert.x == 1 && gyro->invert.y == 1);
        assert(gyro->options.target == GYRO_TO_LEFT);
        assert(gyro->options.axis_x == (length >= 23 ? 3 : 1) && gyro->options.axis_y == 2);
        assert(gyro->options.margin == (length == 24 ? 17 : 32));
        for (unsigned i = 0; i < GYRO_KEYS; ++i) {
            bool stored = !i || length >= 21;
            assert(gyro->keys[i].mode == (stored ? i % 2 : 0));
            assert(gyro->keys[i].key == (stored ? 5 + i : UINT8_MAX));
        }
        assert(gyro->curve.end.x == 240 << 4 && gyro->curve.end.y == 238 << 7);
        assert(live_index->keys == (length >= 21 ? 0x1e0 : 1 << 5));
        assert(live_index->slots == (length >= 21 ? 15 : 1));
    }
}

static void check_curve_records(void)
{
    const uint8_t header[BEFORE_RECORDS] = {0};
    assert(!load_curves(header, BEFORE_RECORDS, BEFORE_RECORDS));

    Records end = {0};
    PUT(&end, 255, 0);
    CurveProfile defaults = load(&end);
    check_motion_lengths(&defaults);

    /* One record of each kind. */
    uint8_t motor[12] = {1}, zeros[12] = {0};
    memcpy(motor + 1, raw_curve, sizeof raw_curve);
    Records records = {0};
    put_stick(&records, CURVE_LEFT_STICK, 7);
    put_stick(&records, CURVE_RIGHT_STICK, 2);
    put_record(&records, CURVE_LT, raw_curve, sizeof raw_curve);
    put_record(&records, CURVE_RT, raw_curve, sizeof raw_curve);
    put_record(&records, CURVE_MOTION, motion, sizeof motion);
    for (unsigned tag = CURVE_LOCAL_LEFT; tag <= CURVE_GRIP_RIGHT; ++tag)
        put_record(&records, tag, motor, sizeof motor);
    PUT(&records, 255, 0);
    CurveProfile profile = load(&records);
    StickOptions left = profile.left.options, right = profile.right.options;
    assert(left.invert_x && left.invert_y && left.clamp && left.enabled);
    assert(!right.invert_x && right.invert_y && !right.clamp && right.enabled);
    expect_raw(&profile.lt.raw);
    expect_raw(&profile.rt.raw);
    expect_raw(&profile.feedback.local_left);
    expect_raw(&profile.feedback.local_right);
    expect_raw(&profile.feedback.left.curve);
    expect_raw(&profile.feedback.right.curve);
    assert(live_index->axes == 15 && live_index->custom_axes == 15);
    assert(live_index->motors == 15 && live_index->custom_motors == 15);

    /* A record of zeros keeps the previous value, an unknown one is stepped
     * over, and nothing is read past the terminator. */
    Records stick = {0};
    put_stick(&stick, CURVE_LEFT_STICK, 7);
    CurveProfile saved = load(&stick);
    assert(!same_profile(&saved, &defaults));
    records = (Records){0};
    put_record(&records, 34, raw_curve, sizeof raw_curve);
    put(&records, stick.bytes, stick.size);
    put_record(&records, CURVE_LEFT_STICK, zeros, sizeof zeros);
    profile = load(&records);
    assert(same_profile(&profile, &saved));
    records = end;
    put(&records, stick.bytes, stick.size);
    profile = load(&records);
    assert(same_profile(&profile, &defaults));

    /* A truncated record ends the scan, but the ones before it count. */
    for (unsigned stop = 0; stop < stick.size; ++stop) {
        records = stick;
        Records second = {0};
        put_stick(&second, CURVE_RIGHT_STICK, 7);
        put(&records, second.bytes, stop);
        profile = load(&records);
        assert(same_profile(&profile, &saved));
    }

    /* The last of two records wins. */
    records = stick;
    put_stick(&records, CURVE_LEFT_STICK, 2);
    left = load(&records).left.options;
    assert(!left.invert_x && left.invert_y && !left.clamp && left.enabled);
    puts("Curve records, four motion formats, empty, duplicate and truncated data passed");
}

/* The keys that select_curve_input() asks for, and the answers. */
static uint32_t pressed;
static uint8_t asked[GYRO_KEYS];
static unsigned asked_count;

static bool read_key(MappingRuntime *rt, const MappingInput *sample, uint8_t key)
{
    assert(rt == &runtime && sample == &input);
    assert(asked_count < GYRO_KEYS && key < KEY_COUNT);
    asked[asked_count++] = key;
    return pressed >> key & 1;
}

/* What the gates should have remembered, next to what they have. */
static bool expected_latched[GYRO_KEYS], expected_previous[GYRO_KEYS];

static void gate_step(bool enabled, unsigned target)
{
    GyroCurve *gyro = &live_profile()->gyro;
    gyro->enabled = enabled;
    gyro->options.target = target;

    unsigned questions = 0;
    bool active = false;
    uint8_t keys[GYRO_KEYS];
    for (unsigned i = 0; enabled && target && i < GYRO_KEYS; ++i) {
        unsigned key = gyro->keys[i].key;
        bool down = false;
        if (key < KEY_COUNT) {
            keys[questions++] = key;
            down = pressed >> key & 1;
        }
        if (gyro->keys[i].mode == 1) {
            expected_latched[i] ^= down && !expected_previous[i];
            active |= expected_latched[i];
        } else {
            active |= down;
        }
        expected_previous[i] = down;
    }

    asked_count = 0;
    select_curve_input(read_key, &runtime, &input);
    assert(asked_count == questions && !memcmp(asked, keys, questions));
    assert(live_state->gyro.active == active);
    assert(!memcmp(live_state->gyro.latched, expected_latched, sizeof expected_latched));
    assert(!memcmp(live_state->gyro.previous, expected_previous, sizeof expected_previous));
}

static void check_gyro_keys(void)
{
    static const MotionKey keys[GYRO_KEYS] = {{0, 23}, {1, 4}, {1, 8}, {0, 3}};
    curves_init();
    find_state();
    memset(&live_state->gyro, 0, sizeof live_state->gyro);
    memcpy(live_profile()->gyro.keys, keys, sizeof keys);
    for (unsigned mask = 0; mask < 16; ++mask) {
        pressed = 0;
        for (unsigned i = 0; i < GYRO_KEYS; ++i)
            pressed |= (mask >> i & 1u) << keys[i].key;
        gate_step(true, GYRO_TO_RIGHT);
        gate_step(true, GYRO_TO_RIGHT);
        gate_step(false, GYRO_TO_RIGHT);
        gate_step(true, GYRO_TO_NOTHING);
    }
    for (unsigned code = 0; code <= UINT8_MAX; ++code) {
        live_profile()->gyro.keys[0] = (MotionKey){0, code};
        gate_step(true, GYRO_TO_RIGHT);
    }

    /* The gyro and what its keys toggled start over with the bindings. */
    live_state->gyro.latched[1] = live_state->gyro.active = true;
    live_state->gyro.position[0] = 5;
    reset_curves();
    static const GyroState at_rest;
    assert(!memcmp(&live_state->gyro, &at_rest, sizeof at_rest));
    puts("Gyro holds, toggles, missing input and key bounds passed");
}

static void check_axis_transform(void)
{
    curves_init();
    find_state();
    CurveProfile *profile = live_profile();
    CurveState *state = live_state;
    memset(state, 0, sizeof *state);

    /* Inverting the most negative sample must saturate. Clamp the other stick
     * by radius, keeping its direction with a Q12 multiplier. */
    profile->left.options.invert_x = profile->left.options.invert_y = true;
    profile->right.options.clamp = true;
    state->left_stick.input = (AxisPair){-32768, 7};
    state->right_stick.input = (AxisPair){24000, -32000};
    state->lt.input = 1023;
    state->rt.output = 800;
    state->left = 70;
    state->right = 80;
    state->local_left = 90;
    state->local_right = 100;
    transform_axes(profile, state, &frame);
    int scale = (32767 << 12) / 40000;
    assert(frame.sticks[0] == 32767 && frame.sticks[1] == -7);
    assert(frame.sticks[2] == (24000 * scale) >> 12);
    assert(frame.sticks[3] == (-32000 * scale) >> 12);
    assert(frame.lt == 1023 && frame.rt == 0);
    assert(frame.extra.feedback.left == 70 && frame.extra.feedback.right == 80);
    assert(frame.extra.feedback.local_left == 90 && frame.extra.feedback.local_right == 100);
    assert(frame.extra.has_feedback);

    /* Disabled channels leave the caller's values alone. A disabled trigger
     * also clears the last result in the curve state. */
    profile->left.options.enabled = false;
    profile->lt.enabled = false;
    frame.sticks[0] = frame.sticks[1] = 0x5555;
    frame.lt = 0x5555;
    transform_axes(profile, state, &frame);
    assert(frame.sticks[0] == 0x5555 && frame.sticks[1] == 0x5555 && frame.lt == 0x5555);
    assert(!state->lt.output);

    /* Give the gyro a linear curve and select the mouse with no margin. The
     * filter retains one unit of movement and reverses the screen's Y. */
    profile->gyro.curve = profile->left.curve;
    profile->gyro.invert = (GyroInversion){0, 0};
    profile->gyro.options = (GyroOptions){GYRO_TO_MOUSE, GYRO_AXIS_0, GYRO_AXIS_1, 0};
    state->gyro.sample = (AxisPair){1024, 2048};
    state->gyro.active = true;
    transform_axes(profile, state, &frame);
    assert(frame.extra.mouse.dx == 3 && frame.extra.mouse.dy == -7 && frame.extra.has_mouse);
    assert(state->gyro.fraction[0] == 255 && state->gyro.fraction[1] == -255);

    state->gyro.active = false;
    transform_axes(profile, state, &frame);
    assert(!frame.extra.mouse.dx && !frame.extra.mouse.dy);
    for (unsigned i = 0; i < 2; ++i)
        assert(!state->gyro.fraction[i] && !state->gyro.position[i] && !state->gyro.center[i]);
    puts("Radial clamp, trigger gating, feedback and gyro mouse output passed");
}

static void check_tilt_gates(void)
{
    /* A toggles the tilt on a rising edge, B enables it while held. */
    static const struct {
        uint32_t buttons;
        bool active;
    } steps[] = {{0, 0},          {1 << PAD_B, 1}, {1 << PAD_B, 1}, {0, 1},
                 {1 << PAD_B, 0}, {1 << PAD_X, 1}, {0, 0}};
    for (unsigned stick = 0; stick < 2; ++stick) {
        const TiltMapping mapping = {
            .tilt_enabled = true,
            .axis_x = 0,
            .axis_y = 1,
            .stick = stick,
            .invert = 1,
            .gated = true,
            .key_count = 2,
            .toggle = {true, false},
            .key = {PAD_B, PAD_X},
            .tilt = {.end = {32767, 65280}, .slope = {(int32_t)((INT64_C(65280) << 16) / 32767)}},
        };
        tilt_configure(&mapping);
        input = (MappingInput){.accel = {4096, -4096, 0}};
        for (unsigned i = 0; i < ARRAY_SIZE(steps); ++i) {
            input.buttons = steps[i].buttons;
            int16_t axes[4] = {10, -10, 20, -20};
            memcpy(frame.sticks, axes, sizeof axes);
            tilt_apply(&runtime, &input, &frame, 1);
            if (steps[i].active) {
                axes[2 * stick] = 32767;
                axes[2 * stick + 1] = -32768;
            }
            assert(!memcmp(frame.sticks, axes, sizeof axes));
        }
    }
}

/* A mouse on the right stick that has one speed past its dead zone. */
static void configure_mouse(uint16_t speed)
{
    const TiltMapping mapping = {
        .mouse_enabled = true,
        .mouse_stick = 1,
        .mouse = {.start = {100, speed << 8}, .end = {32767, speed << 8}},
    };
    tilt_configure(&mapping);
}

static void move(int x, int y, unsigned elapsed, int dx, int dy)
{
    input = (MappingInput){.sticks = {0, 0, x, y}};
    frame = (FrameResult){0};
    tilt_apply(&runtime, &input, &frame, elapsed);
    assert(frame.extra.mouse.dx == dx && frame.extra.mouse.dy == dy);
    assert(frame.extra.has_mouse == (dx || dy));
}

/* A curve that ends before full travel holds its last value from there on,
 * instead of going on along its slope. */
static void check_curve_ends(void)
{
    TiltMapping mapping = {
        .tilt_enabled = true,
        .axis_y = 1,
        .tilt = {.end = {16384, 32640}, .slope = {(32640 << 16) / 16384}},
    };
    tilt_configure(&mapping);
    input = (MappingInput){.accel = {-4096, -4096, 0}};
    frame = (FrameResult){0};
    tilt_apply(&runtime, &input, &frame, 1);
    assert(frame.sticks[0] == 32767 / 2 && frame.sticks[1] == -(32767 / 2));

    /* 25 pixels a second at the end of the curve, reached at half the
     * deflection. */
    mapping = (TiltMapping){
        .mouse_enabled = true,
        .mouse_stick = 1,
        .mouse = {.end = {128, 1 << 8}, .slope = {(1 << 24) / 128}},
    };
    tilt_configure(&mapping);
    move(256, 0, 40, 1, 0);
}

static void check_motion_output(void)
{
    check_tilt_gates();
    check_curve_ends();

    configure_mouse(1);
    move(100, 0, 20, 0, 0);
    move(100, 0, 20, 1, 0);
    move(0, 100, 20, 0, 0);
    move(0, 99, 1, 0, 0); /* inside the dead zone, discard the half pixel */
    move(0, 100, 20, 0, 0);
    move(0, 100, 20, 0, -1);
    configure_mouse(255);
    move(-32768, -32768, 100, -128, 127);
    puts("Tilt gates, stick saturation, signed mouse fractions and dead zone reset passed");
}

static bool load_motion(const Records *records, unsigned size, unsigned version)
{
    uint8_t *block = malloc(size ? size : 1);
    assert(block);
    memcpy(block, records->bytes, size);
    bool loaded = load_gyro_mappings(block, 0, size, version, 2);
    free(block);
    return loaded;
}

static void refuse_motion(const Records *records)
{
    unsigned before = tilts_configured;
    assert(!load_motion(records, records->size, 10));
    assert(tilts_configured == before);
}

static void check_motion_records(void)
{
    Records tilt = {0}, mouse = {0}, mask = {0}, end = {0};
    PUT(&tilt, TILT_TO_STICK, 18, 0, 1, 1, 3, 0, 0, 255, 255, 0, 0, 0, 0, 0, 2, 0, 2, 1, 23);
    PUT(&mouse, STICK_TO_MOUSE, 11, 1, 1, 0, 0, 255, 255, 0, 0, 0, 0, 0);
    PUT(&mask, LAYER_MASK, 3, 0, 15, 7);
    PUT(&end, END_MAPPING, 0);

    Records all = tilt;
    put(&all, mouse.bytes, mouse.size);
    put(&all, mask.bytes, mask.size);
    put(&all, end.bytes, end.size);
    assert(load_motion(&all, all.size, 10) && tilt_mapped());
    const TiltMapping *mapping = &live_tilt;
    assert(mapping->tilt_enabled && mapping->axis_x == 0 && mapping->axis_y == 1);
    assert(mapping->stick == 1 && mapping->invert == 3);
    assert(mapping->mouse_enabled && mapping->mouse_stick == 1 && mapping->exclusive);
    assert(mapping->gated && mapping->key_count == 2);
    assert(!mapping->toggle[0] && mapping->key[0] == 2);
    assert(mapping->toggle[1] && mapping->key[1] == 23);
    static const uint8_t suppressed[4] = {7};
    assert(!memcmp(mapping->suppressed, suppressed, sizeof suppressed));
    assert(mapping->tilt.end.x == 32767 && mapping->tilt.end.y == 65280);
    assert(mapping->mouse.end.x == 32767 && mapping->mouse.end.y == 65280);

    /* A second record of a kind, and one cut short, refuse the blob, and what
     * was loaded before stays. */
    const Records *items[] = {&tilt, &mouse, &mask};
    for (unsigned i = 0; i < ARRAY_SIZE(items); ++i) {
        Records twice = *items[i];
        put(&twice, items[i]->bytes, items[i]->size);
        put(&twice, end.bytes, end.size);
        refuse_motion(&twice);
        for (unsigned size = 0; size <= items[i]->size; ++size) {
            Records cut = *items[i];
            cut.size = size;
            refuse_motion(&cut);
        }
    }
    Records bad = end;
    put(&bad, end.bytes, end.size);
    refuse_motion(&bad);
    bad = tilt;
    PUT(&bad, END_MAPPING, 0, 0);
    refuse_motion(&bad);
    bad = (Records){0};
    PUT(&bad, LAYER_MASK, 3, 2, 7, 7, END_MAPPING, 0); /* a layer the blob does not have */
    refuse_motion(&bad);
    bad = (Records){0};
    PUT(&bad, LAYER_MASK, 3, 0, 4, 7, END_MAPPING, 0); /* suppresses what it does not know */
    refuse_motion(&bad);
    bad = tilt;
    bad.bytes[bad.size - 1] = KEY_COUNT;
    put(&bad, end.bytes, end.size);
    refuse_motion(&bad);
    assert(tilt_mapped());

    /* Two trigger zones, a left stick zone and the exclusive right-stick
     * mouse take their axes away. The gyro still reaches the left stick. */
    static MappingLayer layer;
    layer.triggers[LEFT].enabled = layer.triggers[RIGHT].enabled = true;
    layer.triggers[LEFT].count = layer.triggers[RIGHT].count = 1;
    layer.sticks[LEFT].enabled = true;
    layer.sticks[LEFT].count = 1;
    find_state();
    live_profile()->gyro.enabled = true;
    live_profile()->gyro.options.target = GYRO_TO_LEFT;
    live_state->gyro.stick_x = -11;
    live_state->gyro.stick_y = 12;
    frame = (FrameResult){.sticks = {1, 2, 3, 4}, .buttons = 5, .lt = 6, .rt = 7};
    mask_axes(&layer, &frame);
    static const int16_t left_alone[4] = {-11, 12, 0, 0};
    assert(!memcmp(frame.sticks, left_alone, sizeof left_alone));
    assert(frame.buttons == 5 && !frame.lt && !frame.rt);

    /* A layer without a mask, one past the masks and one without zones lose
     * the axes of the exclusive mouse alone. */
    static const int16_t right_alone[4] = {1, 2, 0, 0};
    for (unsigned id = 0; id < 5; ++id) {
        layer.id = id;
        layer.triggers[LEFT].count = layer.triggers[RIGHT].count = layer.sticks[LEFT].count = !!id;
        frame = (FrameResult){.sticks = {1, 2, 3, 4}, .lt = 6, .rt = 7};
        mask_axes(&layer, &frame);
        assert(!memcmp(frame.sticks, right_alone, sizeof right_alone));
        assert(frame.lt == 6 && frame.rt == 7);
    }

    /* An older version has no such mappings and clears the ones in use. */
    assert(load_motion(&end, end.size, 9) && !tilt_mapped());
    static const TiltMapping none;
    assert(!memcmp(&live_tilt, &none, sizeof none));
    puts("Motion records, duplicate and truncated tags, layer masks and legacy reset passed");
}

int main(void)
{
    check_default_gyro();
    check_default_trigger();
    check_curve_index();
    check_curve_records();
    check_gyro_keys();
    check_axis_transform();
    check_motion_output();
    check_motion_records();
    return 0;
}
