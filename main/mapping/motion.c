#include "motion.h"
#include "curves.h"
#include "input/axis_math.h"
#include <stdbool.h>

MotionMapping motion_mapping;
static int64_t mouse_remainder_x, mouse_remainder_y;
static uint8_t tilt_previous[2], tilt_latched[2];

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

/* Separate axis limits let GCC lay out the saturation branches as in 7.2.2.8.
 * The probabilities only affect code generation. */
#define DEFINE_CLAMP(name, type, range, p)                  \
    static inline type name(int32_t value)                  \
    {                                                       \
        if (value > range##_MAX)                            \
            return range##_MAX;                             \
        if (__builtin_expect_with_probability(              \
                value < range##_MIN, 1, p))                 \
            return range##_MIN;                             \
        return value;                                       \
    }

DEFINE_CLAMP(clamp_tilt_x, int16_t, INT16, 0.01)
DEFINE_CLAMP(clamp_tilt_y, int16_t, INT16, 0.02)
DEFINE_CLAMP(clamp_mouse_x, int8_t, INT8, 0.02)
DEFINE_CLAMP(clamp_mouse_y, int8_t, INT8, 0.01)

#undef DEFINE_CLAMP

static inline bool tilt_active(const MappingInput *input)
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
static inline int32_t integrate_motion(int axis, uint32_t speed, uint32_t radius,
                                       uint32_t elapsed, int64_t *remainder)
{
    const int units_per_pixel = 1000 * 256;
    int64_t velocity = (int64_t)axis * speed / radius;
    int64_t sum = velocity * elapsed + *remainder;
    *remainder = sum % units_per_pixel;
    return sum / units_per_pixel;
}

static inline void apply_tilt(int16_t *axes, int32_t x, int32_t y)
{
    axes[0] = clamp_tilt_x(axes[0] + x);
    axes[1] = clamp_tilt_y(axes[1] + y);
}

void map_gyro(const MappingInput *input, MappingResult *out, uint32_t elapsed)
{
    if (motion_mapping.tilt_enabled && tilt_active(input)) {
        int32_t x = scale_gyro(input, motion_mapping.axis_x, motion_mapping.invert & 1);
        int32_t y = scale_gyro(input, motion_mapping.axis_y, (motion_mapping.invert >> 1) & 1);
        if (__builtin_expect_with_probability(motion_mapping.stick != 0, 1, 0.53))
            apply_tilt(out->sticks + 2, x, y);
        else
            apply_tilt(out->sticks, x, y);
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
    uint16_t level = __builtin_expect_with_probability(radius > INT16_MAX, 1, 0.35)
                   ? INT16_MAX : (uint16_t)radius;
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
