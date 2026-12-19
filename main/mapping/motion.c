#include "layer.h"
#include "curves.h"
#include "input/axis_math.h"
#include <stdbool.h>
#include <stdlib.h>

typedef struct {
    uint8_t tilt_enabled;
    uint8_t axis_x, axis_y, stick, invert;
    uint8_t mouse_enabled, mouse_stick, exclusive;
    uint8_t gated, key_count, toggle[2], key[2];
    uint8_t suppressed[4];
    Curve tilt, mouse;
} MotionMapping;

_Static_assert(sizeof(MotionMapping) == 84, "motion bindings");

static MotionMapping motion_mapping;
static int64_t mouse_remainder_x, mouse_remainder_y;
static uint8_t tilt_previous[2], tilt_latched[2];

static bool validate_action(const uint8_t *action, uint8_t *used, uint8_t layers, bool zone)
{
    switch (action[0]) {
    case ACTION_BUTTON:
        return action[1] < 14;
    case ACTION_KEY:
        return action[1] != UINT8_MAX || action[2] != 0;
    case ACTION_MOUSE:
        return action[1] < 8;
    case ACTION_TURBO: {
        if (action[1] >= 14)
            return 0;
        uint16_t interval = read_u16(action + 2);
        return interval && interval <= UINT16_MAX / 10;
    }
    case ACTION_SHIFT:
    case ACTION_LAYER:
        return !zone && action[1] < layers;
    case ACTION_MACRO:
        used[action[1] >> 3] |= 1u << (action[1] & 7);
        return 1;
    case ACTION_MEDIA:
    case ACTION_MOVE:
    case ACTION_SCROLL:
    case ACTION_LEFT_STICK:
    case ACTION_RIGHT_STICK:
    case ACTION_LEFT_TRIGGER:
    case ACTION_RIGHT_TRIGGER:
    case ACTION_MOTION:
        return 1;
    default:
        return 0;
    }
}

static int read_zone_flag(const uint8_t *data, uint32_t pos, uint32_t size)
{
    if (pos >= size)
        return -1;
    uint8_t flag = data[pos];
    if (flag > 1)
        return -1;
    if (flag)
        return 1;
    return 0;
}

/* Version 10 validates the complete set of references in each layer before
 * loading any bindings. Macro IDs are bytes, including sparse IDs above 15. */
int validate_actions(const uint8_t *data, uint32_t size)
{
    if (size < XMUL_LAYERS || data[8] != 1 ||
        !data[XMUL_GLOBAL] || data[XMUL_GLOBAL] > 4)
        return 0;

    /* Wire steps have one event byte, an action and a 16-bit timestamp. */
    const unsigned step_bytes = sizeof(Action) + 3;
    uint8_t layers = data[XMUL_GLOBAL];
    uint32_t pos = XMUL_LAYERS;
    for (uint8_t layer_id = 0; layer_id < layers; ++layer_id) {
        uint8_t defined[32] = {0};
        uint8_t used[32] = {0};

        if (size - pos < XMUL_LAYER || data[pos] != layer_id)
            return 0;
        uint16_t activators = read_u16(data + pos + 2);
        uint16_t macros = read_u16(data + pos + 4);
        if (activators > XMUL_MAX_ACTIVATORS || macros > 16)
            return 0;
        pos += XMUL_LAYER;

        for (uint16_t i = 0; i < activators; ++i) {
            if (size - pos < XMUL_ACTIVATOR || data[pos] >= KEY_COUNT)
                return 0;
            uint8_t count = data[pos + 1];
            if (!count || count > 5)
                return 0;
            uint32_t offset = pos + XMUL_ACTIVATOR;
            if (count * sizeof(BindingAction) > size - offset)
                return 0;

            /* The event precedes each action. Keep the cursor as an address
             * because its last increment can pass the end of a truncated buffer. */
            uintptr_t cursor = (uintptr_t)(data + offset + 1);
            uint32_t end = offset + count * sizeof(BindingAction);
            for (; offset != end; offset += sizeof(BindingAction)) {
                const uint8_t *action = (const uint8_t *)cursor;
                if (action[-1] > ON_TOGGLE || !validate_action(action, used, layers, false))
                    return 0;
                cursor += sizeof(BindingAction);
            }
            pos = offset;
        }

        for (uint16_t i = 0; i < macros; ++i) {
            if (size - pos < XMUL_MACRO)
                return 0;
            uint8_t id = data[pos];
            uint8_t count = data[pos + 4];
            if ((defined[id >> 3] & (1u << (id & 7))) || data[pos + 1] > 3 || count > 32)
                return 0;
            defined[id >> 3] |= 1u << (id & 7);
            pos += XMUL_MACRO;
            if (size - pos < count * step_bytes)
                return 0;

            uint16_t previous = 0;
            for (unsigned j = 0; j < count; ++j) {
                if (data[pos] > 1 || !validate_action(data + pos + 1, used, layers, false))
                    return 0;
                uint16_t time = read_u16(data + pos + 5);
                if (time < previous)
                    return 0;
                previous = time;

                uint8_t type = data[pos + 1];
                if (type == ACTION_MACRO || type == ACTION_TURBO ||
                    type == ACTION_SHIFT || type == ACTION_LAYER)
                    return 0;
                pos += step_bytes;
            }
        }

        for (uint8_t axis = 0; axis < 4; ++axis) {
            int enabled = read_zone_flag(data, pos, size);
            ++pos;
            if (enabled < 0)
                return 0;
            if (!enabled)
                continue;

            uint8_t count, slots;
            unsigned stride;
            unsigned remaining = size - pos;
            bool stick = axis >= 2;
            switch (axis) {
            default: {
                /* Sticks reserve all eight zones even when only one is used. */
                if (remaining < 2)
                    return 0;
                uint8_t mode = data[pos++];
                count = data[pos++];
                if (mode > 2)
                    return 0;
                if (!count || count > 8)
                    return 0;
                slots = 8;
                stride = sizeof(StickZone);
            }
            check_zones: {
                unsigned bytes = slots * stride;
                if (size - pos < bytes)
                    return 0;
                uint8_t j = 0;
                do {
                    const uint8_t *zone = data + pos + j * stride;
                    if (zone[0] >= zone[1] || (stick && zone[2] >= 8) ||
                        !validate_action(zone + (stick ? 3 : 2), used, layers, true))
                        return 0;
                } while (++j < count);
                pos += bytes;
                break;
            }
            case 0:  /* Left and right triggers use only the declared slots. */
            case 1:
                if (!remaining)
                    return 0;
                count = data[pos++];
                if (!count || count > 4)
                    return 0;
                slots = count;
                stride = sizeof(TriggerZone);
                goto check_zones;
            }
        }

        for (uint8_t i = 0; i < sizeof used; ++i)
            if (used[i] & (uint8_t)~defined[i])
                return 0;
    }
    if (pos >= size)
        return 0;
    return 1;
}

static int setup_gyro_curve(const uint8_t *data, Curve *curve)
{
    Curve8 raw = {0};
    if (data[4] > 2 || data[0] >= data[2])
        return 0;
    raw.start.x = data[0];
    raw.start.y = data[1];
    raw.end.x = data[2];
    raw.end.y = data[3];
    raw.count = data[4];
    uint8_t previous = raw.start.x;
    for (uint8_t i = 0; i < raw.count; ++i) {
        raw.points[i].x = data[5 + i * 2];
        raw.points[i].y = data[6 + i * 2];
        if (raw.points[i].x < previous || raw.points[i].x > raw.end.x)
            return 0;
        previous = raw.points[i].x;
    }
    expand_stick_curve(&raw, curve);
    curve->start.y = raw.start.y << 8;
    curve->end.y = raw.end.y << 8;
    if (raw.count)
        curve->points[0].y = raw.points[0].y << 8;
    if (raw.count > 1)
        curve->points[1].y = raw.points[1].y << 8;
    calc_slopes(curve);
    return 1;
}

static int32_t scale_gyro(const MappingInput *input, uint8_t axis, uint8_t invert)
{
    /* Tilt is absolute, measured against one g on the accelerometer. */
    int value = axis == 0 ? -input->accel[0] : axis == 1 ? input->accel[1] : input->accel[2];
    uint8_t negative = value < 0;
    unsigned level = (unsigned)abs(value) * INT16_MAX / 4096;
    if (level > INT16_MAX)
        level = INT16_MAX;
    int result = 0;
    const Curve *curve = &motion_mapping.tilt;
    if (level && level >= curve->start.x)
        result = (uint32_t)eval_curve(level, curve, 1) * INT16_MAX / (255u << 8);
    return negative != invert ? -result : result;
}

int load_gyro_mappings(const uint8_t *data, uint32_t offset, uint32_t size,
                       uint32_t version, uint8_t layers)
{
    MotionMapping config = {0};
    if (version >= 10) {
        uint8_t seen[4] = {0};
        int tilt = 0, mouse = 0;
        for (;;) {
            if (offset >= size || size - offset < 2)
                return 0;
            uint8_t tag = data[offset], length = data[offset + 1];
            offset += 2;
            if (length > size - offset)
                return 0;
            const uint8_t *item = data + offset;
            offset += length;
            if (tag == END_MAPPING) {
                if (length || offset != size)
                    return 0;
                break;
            }
            if (tag == TILT_TO_STICK) {
                if (tilt || length != 18 || item[0] > 2 || item[1] > 2 ||
                    item[2] > 1 || item[3] > 3)
                    return 0;
                config.axis_x = item[0];
                config.axis_y = item[1];
                config.stick = item[2];
                config.invert = item[3];
                if (!setup_gyro_curve(item + 4, &config.tilt))
                    return 0;
                config.tilt_enabled = 1;
                if (item[13] != UINT8_MAX) {
                    if (item[13] > 2)
                        return 0;
                    config.gated = 1;
                    config.key_count = item[13];
                    for (uint8_t i = 0; i < config.key_count; ++i) {
                        if (item[14 + i * 2] > 1 || item[15 + i * 2] >= KEY_COUNT)
                            return 0;
                        config.toggle[i] = item[14 + i * 2];
                        config.key[i] = item[15 + i * 2];
                    }
                }
                tilt = 1;
            } else if (tag == STICK_TO_MOUSE) {
                if (mouse || length != 11 || item[0] > 1 || item[1] > 1)
                    return 0;
                if (!setup_gyro_curve(item + 2, &config.mouse))
                    return 0;
                config.mouse_enabled = 1;
                config.mouse_stick = item[0];
                config.exclusive = item[1];
                mouse = 1;
            } else if (tag == LAYER_MASK) {
                if (length != 3 || item[0] >= layers || item[0] >= 4 ||
                    item[1] > 15 || (item[2] & ~item[1]) || seen[item[0]]++)
                    return 0;
                config.suppressed[item[0]] = item[2];
            }
        }
    }
    motion_mapping = config;
    reset_gyro_mapping();
    return 1;
}

int gyro_mapped(void)
{
    return motion_mapping.tilt_enabled || motion_mapping.mouse_enabled;
}

void reset_gyro_mapping(void)
{
    mouse_remainder_y = 0;
    mouse_remainder_x = 0;
    memset(tilt_previous, 0, sizeof tilt_previous);
    memset(tilt_latched, 0, sizeof tilt_latched);
}

enum { MASK_LT = 1, MASK_RT = 2, MASK_LEFT = 4, MASK_RIGHT = 8 };

void mask_axes(MappingResult *out)
{
    uint8_t mask = layer.id < 4 ? motion_mapping.suppressed[layer.id] : 0;
    if (!layer.lt_enabled || !layer.lt_count)
        mask &= ~MASK_LT;
    if (!layer.rt_enabled || !layer.rt_count)
        mask &= ~MASK_RT;
    if (!layer.left_enabled || !layer.left || !layer.left->count)
        mask &= ~MASK_LEFT;
    if (!layer.right_enabled || !layer.right || !layer.right->count)
        mask &= ~MASK_RIGHT;
    if (motion_mapping.mouse_enabled && motion_mapping.exclusive)
        mask |= motion_mapping.mouse_stick ? MASK_RIGHT : MASK_LEFT;
    if (mask & MASK_LT)
        out->lt = 0;
    if (mask & MASK_RT)
        out->rt = 0;

    /* A suppressed stick can still receive gyro input. */
    if (mask & MASK_LEFT) {
        out->sticks[0] = 0;
        out->sticks[1] = 0;
        if (curves.gyro.enabled && curves.gyro.options.target == 1) {
            out->sticks[0] = axes.gyro.stick_x;
            out->sticks[1] = axes.gyro.stick_y;
        }
    }
    if (mask & MASK_RIGHT) {
        out->sticks[2] = 0;
        out->sticks[3] = 0;
        if (curves.gyro.enabled && curves.gyro.options.target == 2) {
            out->sticks[2] = axes.gyro.stick_x;
            out->sticks[3] = axes.gyro.stick_y;
        }
    }
}

/* X and Y saturate at the same limits. Sharing both clamps changes the
 * placement of the overflow branches in the 7.2.2.8 image. */
static int16_t clamp_tilt_y(int32_t value)
{
    if (value > INT16_MAX)
        return INT16_MAX;
    return value >= INT16_MIN ? (int16_t)value : INT16_MIN;
}

static int8_t clamp_mouse_x(int32_t value)
{
    if (value > INT8_MAX)
        return INT8_MAX;
    return value >= INT8_MIN ? (int8_t)value : INT8_MIN;
}

static int8_t clamp_mouse_y(int32_t value)
{
    if (value > INT8_MAX)
        return INT8_MAX;
    if (value < INT8_MIN)
        return INT8_MIN;
    return value;
}

static uint16_t mouse_level(uint32_t radius)
{
    if (radius > INT16_MAX)
        return INT16_MAX;
    else
        return radius;
}

static bool has_tilt(void)
{
    if (motion_mapping.tilt_enabled)
        return true;
    return false;
}

static bool tilt_active(const MappingInput *input)
{
    if (!motion_mapping.gated)
        return true;
    bool active = false;
    for (uint8_t i = 0; i < motion_mapping.key_count; ++i) {
        bool down = button_down(input, motion_mapping.key[i]);
        if (motion_mapping.toggle[i]) {
            if (down && !tilt_previous[i])
                tilt_latched[i] = !tilt_latched[i];
            active = active || tilt_latched[i];
        } else {
            active = active || down;
        }
        tilt_previous[i] = down;
    }
    return active;
}

/* Mouse speed uses eight fractional bits. Keep the sub-pixel remainder
 * between frames and discard it when the stick enters the dead zone. */
static int32_t integrate_motion(int axis, uint32_t speed, uint32_t radius,
                                uint32_t elapsed, int64_t *remainder)
{
    const int units_per_pixel = 1000 * 256;
    int64_t velocity = (int64_t)axis * speed / radius;
    int64_t sum = velocity * elapsed + *remainder;
    *remainder = sum % units_per_pixel;
    return sum / units_per_pixel;
}

static void apply_tilt(int16_t *axes, int32_t x, int32_t y)
{
    axes[0] = clamp_axis(axes[0] + x);
    axes[1] = clamp_tilt_y(axes[1] + y);
}

/* Return the offset of the right stick if the left one was skipped. */
static unsigned apply_left_tilt(int16_t *axes, int32_t x, int32_t y)
{
    if (motion_mapping.stick) {
        return 2;
    } else {
        apply_tilt(axes, x, y);
        return 0;
    }
}

void map_gyro(const MappingInput *input, MappingResult *out, uint32_t elapsed)
{
    if (has_tilt() && tilt_active(input)) {
        int32_t x = scale_gyro(input, motion_mapping.axis_x, motion_mapping.invert & 1);
        int32_t y = scale_gyro(input, motion_mapping.axis_y, (motion_mapping.invert >> 1) & 1);
        unsigned offset = apply_left_tilt(out->sticks, x, y);
        if (offset)
            apply_tilt(out->sticks + offset, x, y);
    }

    if (!motion_mapping.mouse_enabled)
        return;

    int x, y;
    if (motion_mapping.mouse_stick) {
        x = input->sticks[2];
        y = input->sticks[3];
    } else {
        x = input->sticks[0];
        y = input->sticks[1];
    }
    uint32_t radius = integer_sqrt((uint32_t)(x * x) + (uint32_t)(y * y));
    uint16_t level = mouse_level(radius);
    if (!level || level < motion_mapping.mouse.start.x) {
        mouse_remainder_y = 0;
        mouse_remainder_x = 0;
        return;
    }

    uint32_t speed = eval_curve(level, &motion_mapping.mouse, 1) * 25u;
    int32_t dx = integrate_motion(x, speed, radius, elapsed, &mouse_remainder_x);
    int32_t dy = integrate_motion(-y, speed, radius, elapsed, &mouse_remainder_y);
    out->mouse.dx = clamp_mouse_x(out->mouse.dx + dx);
    out->mouse.dy = clamp_mouse_y(out->mouse.dy + dy);
    out->has_mouse = out->has_mouse || dx || dy;
}
