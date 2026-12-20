#include "mapping/tilt.h"
#include "mapping/config.h"
#include "mapping/curves.h"
#include "mapping/runtime.h"
#include "base/axis_math.h"
#include <stdbool.h>
#include <stdlib.h>

MotionMapping motion_mapping;
static int64_t mouse_remainder_x, mouse_remainder_y;
static uint8_t tilt_previous[2], tilt_latched[2];

enum {
    /* What the accelerometer reads for one g. */
    ONE_G = 4096,
    /* tilt_load.c widens the output bytes of the tilt and mouse curves by
     * eight bits. */
    TILT_LEVEL_FULL = UINT8_MAX << 8,
    /* From the factory image. The top of the mouse curve comes to about 6400
     * pixels a second. */
    MOUSE_SPEED_GAIN = 25
};

static int32_t scale_gyro(const MappingInput *input, uint8_t axis, uint8_t invert)
{
    /* Tilt is absolute, measured against one g on the accelerometer. */
    int value = axis == 0 ? -input->accel[0] : axis == 1 ? input->accel[1] : input->accel[2];
    uint8_t negative = value < 0;
    unsigned level = (unsigned)abs(value) * INT16_MAX / ONE_G;
    if (level > INT16_MAX)
        level = INT16_MAX;
    int result = 0;
    const Curve *curve = &motion_mapping.tilt;
    if (level && level >= curve->start.x)
        result = (int)((uint32_t)eval_curve(level, curve, 1) * INT16_MAX / TILT_LEVEL_FULL);
    return negative != invert ? -result : result;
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
    return (int16_t)(value >= INT16_MIN ? value : INT16_MIN);
}

static int8_t clamp_mouse_x(int32_t value)
{
    if (value > INT8_MAX)
        return INT8_MAX;
    return (int8_t)(value >= INT8_MIN ? value : INT8_MIN);
}

static int8_t clamp_mouse_y(int32_t value)
{
    if (value > INT8_MAX)
        return INT8_MAX;
    if (value < INT8_MIN)
        return INT8_MIN;
    return (int8_t)value;
}

static uint16_t mouse_level(uint32_t radius)
{
    if (radius > INT16_MAX)
        return INT16_MAX;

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
static int32_t integrate_motion(int axis, uint32_t speed, uint32_t radius, uint32_t elapsed,
                                int64_t *remainder)
{
    const int units_per_pixel = 1000 * 256; /* milliseconds, and 1/256 pixel */
    int64_t velocity = (int64_t)axis * speed / radius;
    int64_t sum = velocity * elapsed + *remainder;
    *remainder = sum % units_per_pixel;
    return (int32_t)(sum / units_per_pixel);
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
    }
    apply_tilt(axes, x, y);
    return 0;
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

    uint32_t speed = eval_curve(level, &motion_mapping.mouse, 1) * MOUSE_SPEED_GAIN;
    int32_t dx = integrate_motion(x, speed, radius, elapsed, &mouse_remainder_x);
    int32_t dy = integrate_motion(-y, speed, radius, elapsed, &mouse_remainder_y);
    out->mouse.dx = clamp_mouse_x(out->mouse.dx + dx);
    out->mouse.dy = clamp_mouse_y(out->mouse.dy + dy);
    out->has_mouse = out->has_mouse || dx || dy;
}
