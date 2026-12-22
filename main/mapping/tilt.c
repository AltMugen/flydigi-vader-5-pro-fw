#include "mapping/tilt.h"
#include "base/ram_code.h"
#include "mapping/curves.h"
#include "mapping/runtime.h"
#include "base/axis_math.h"
#include "base/side.h"
#include "base/util.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

/* The mappings of the loaded profile. tilt_configure() replaces them. */
static TiltMapping tilt_mapping;

/* What the mappings carry from one pass to the next. tilt_reset() clears it. */
static struct {
    int64_t remainder_x, remainder_y; /* of the mouse, in 1/256000 pixel */
    bool previous[2], latched[2];     /* the gate keys: down last pass, toggled on */
} tilt_state;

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

static int32_t tilt_deflection(const MappingInput *input, uint8_t axis, bool invert)
{
    /* Tilt is absolute, measured against one g on the accelerometer. */
    int value = axis == 0 ? -input->accel[0] : axis == 1 ? input->accel[1] : input->accel[2];
    bool negative = value < 0;
    unsigned level = (unsigned)abs(value) * INT16_MAX / ONE_G;
    if (level > INT16_MAX)
        level = INT16_MAX;
    int result = 0;
    const Curve *curve = &tilt_mapping.tilt;
    if (level && level >= curve->start.x)
        result = (int)((uint32_t)eval_curve(level, curve, true) * INT16_MAX / TILT_LEVEL_FULL);
    return negative != invert ? -result : result;
}

bool tilt_mapped(void)
{
    return tilt_mapping.tilt_enabled || tilt_mapping.mouse_enabled;
}

void tilt_reset(void)
{
    tilt_state.remainder_y = 0;
    tilt_state.remainder_x = 0;
    memset(tilt_state.previous, 0, sizeof tilt_state.previous);
    memset(tilt_state.latched, 0, sizeof tilt_state.latched);
}

void tilt_configure(const TiltMapping *mapping)
{
    tilt_mapping = *mapping;
    tilt_reset();
}

enum { MASK_LT = 1, MASK_RT = 2, MASK_LEFT = 4, MASK_RIGHT = 8 };

RAM_CODE void mask_axes(const MappingLayer *layer, FrameResult *out)
{
    uint8_t mask =
        layer->id < ARRAY_SIZE(tilt_mapping.suppressed) ? tilt_mapping.suppressed[layer->id] : 0;
    if (!layer->triggers[LEFT].enabled || !layer->triggers[LEFT].count)
        mask &= ~MASK_LT;
    if (!layer->triggers[RIGHT].enabled || !layer->triggers[RIGHT].count)
        mask &= ~MASK_RT;
    if (!layer->sticks[LEFT].enabled || !layer->sticks[LEFT].count)
        mask &= ~MASK_LEFT;
    if (!layer->sticks[RIGHT].enabled || !layer->sticks[RIGHT].count)
        mask &= ~MASK_RIGHT;
    if (tilt_mapping.mouse_enabled && tilt_mapping.exclusive)
        mask |= tilt_mapping.mouse_stick ? MASK_RIGHT : MASK_LEFT;
    if (mask & MASK_LT)
        out->lt = 0;
    if (mask & MASK_RT)
        out->rt = 0;

    /* A suppressed stick can still receive gyro input. */
    if (mask & MASK_LEFT)
        curves_gyro_stick(LEFT, &out->sticks[AXIS_LX]);
    if (mask & MASK_RIGHT)
        curves_gyro_stick(RIGHT, &out->sticks[AXIS_RX]);
}

static uint16_t mouse_level(uint32_t radius)
{
    if (radius > INT16_MAX)
        return INT16_MAX;

    return radius;
}

static bool tilt_active(MappingRuntime *rt, const MappingInput *input)
{
    if (!tilt_mapping.gated)
        return true;
    bool active = false;
    for (uint8_t i = 0; i < tilt_mapping.key_count; ++i) {
        bool down = button_down(rt, input, tilt_mapping.key[i]);
        if (tilt_mapping.toggle[i]) {
            if (down && !tilt_state.previous[i])
                tilt_state.latched[i] = !tilt_state.latched[i];
            active = active || tilt_state.latched[i];
        } else {
            active = active || down;
        }
        tilt_state.previous[i] = down;
    }
    return active;
}

/* Mouse speed uses eight fractional bits. Keep the sub-pixel remainder
 * between frames and discard it when the stick enters the dead zone. */
static int32_t integrate_mouse(int axis, uint32_t speed, uint32_t radius, uint32_t elapsed,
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
    axes[1] = clamp_axis(axes[1] + y);
}

/* The X axis of the stick a mapping names; Y follows it. A mapping names the
 * left stick with zero and the right one with anything else. */
static StickAxis stick_x_axis(uint8_t stick)
{
    return stick ? AXIS_RX : AXIS_LX;
}

void tilt_apply(MappingRuntime *rt, const MappingInput *input, FrameResult *out, uint32_t elapsed)
{
    if (tilt_mapping.tilt_enabled && tilt_active(rt, input)) {
        int32_t x = tilt_deflection(input, tilt_mapping.axis_x, tilt_mapping.invert & 1);
        int32_t y = tilt_deflection(input, tilt_mapping.axis_y, (tilt_mapping.invert >> 1) & 1);
        apply_tilt(&out->sticks[stick_x_axis(tilt_mapping.stick)], x, y);
    }

    if (!tilt_mapping.mouse_enabled)
        return;

    const int16_t *stick = &input->sticks[stick_x_axis(tilt_mapping.mouse_stick)];
    int x = stick[0], y = stick[1];
    uint32_t radius = integer_sqrt((uint32_t)(x * x) + (uint32_t)(y * y));
    uint16_t level = mouse_level(radius);
    if (!level || level < tilt_mapping.mouse.start.x) {
        tilt_state.remainder_y = 0;
        tilt_state.remainder_x = 0;
        return;
    }

    uint32_t speed = eval_curve(level, &tilt_mapping.mouse, true) * MOUSE_SPEED_GAIN;
    int32_t dx = integrate_mouse(x, speed, radius, elapsed, &tilt_state.remainder_x);
    int32_t dy = integrate_mouse(-y, speed, radius, elapsed, &tilt_state.remainder_y);
    /* clamp_mouse() takes 16 bits, and a long frame can give more. */
    out->extra.mouse.dx = clamp_mouse(clamp_axis(out->extra.mouse.dx + dx));
    out->extra.mouse.dy = clamp_mouse(clamp_axis(out->extra.mouse.dy + dy));
    out->extra.has_mouse = out->extra.has_mouse || dx || dy;
}
