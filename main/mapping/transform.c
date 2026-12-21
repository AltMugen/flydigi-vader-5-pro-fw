#include "mapping/transform.h"
#include "base/axis_math.h"
#include "base/ram_code.h"
#include <stdbool.h>

enum {
    /* The ratio of the mapped radius to the measured one is Q12. */
    RADIAL_SHIFT = 12,
    /* The mouse filter's margin comes from the profile in units of 16. */
    MARGIN_SHIFT = 4,
    /* The fastest the gyro moves the cursor in one report, in 1/256 pixel. */
    MOUSE_SPEED_MAX = INT8_MAX << MOUSE_FRACTION_BITS
};

static inline int16_t axis_direction(int16_t value, bool invert)
{
    if (!invert)
        return value;
    return (int16_t)(value == INT16_MIN ? INT16_MAX : -value);
}

/* Scale both components by the same Q12 factor. The curve still sees
 * radius zero, but the center has no direction to project onto. */
static inline void radial(const Curve *curve, int16_t x, int16_t y, bool clamp, bool invert_x,
                          bool invert_y, int16_t *out_x, int16_t *out_y)
{
    uint32_t length_squared = (uint32_t)(x * x) + (uint32_t)(y * y);
    uint32_t radius = 0;
    if (length_squared != 0)
        radius = integer_sqrt(length_squared);

    uint16_t mapped = eval_curve(radius, curve, clamp);
    int32_t dx = 0, dy = 0;

    if (radius) {
        uint32_t scale = ((uint32_t)mapped << RADIAL_SHIFT) / radius;
        dx = (int32_t)(((int64_t)x * scale) >> RADIAL_SHIFT);
        dy = (int32_t)(((int64_t)y * scale) >> RADIAL_SHIFT);
    }

    if (invert_x)
        dx = -dx;
    if (invert_y)
        dy = -dy;

    *out_x = clamp_axis(dx);
    *out_y = clamp_axis(dy);
}

static inline void map_stick(const StickCurve *stick, const AxisPair *input, int16_t *out_x,
                             int16_t *out_y)
{
    const Curve *curve = &stick->curve;
    const StickOptions *options = &stick->options;

    if (!options->clamp && curve_is_linear(curve, STICK_LEVEL_FULL, STICK_LEVEL_FULL)) {
        *out_x = axis_direction(input->x, options->invert_x);
        *out_y = axis_direction(input->y, options->invert_y);
    } else {
        radial(curve, input->x, input->y, options->clamp, options->invert_x, options->invert_y,
               out_x, out_y);
    }
}

static inline void apply_stick(const StickCurve *stick, StickState *state, int16_t dest[2])
{
    if (stick->options.enabled) {
        map_stick(stick, &state->input, &state->output.x, &state->output.y);
        int16_t x = state->output.x, y = state->output.y;
        dest[0] = x;
        dest[1] = y;
    }
}

static inline void apply_trigger(const TriggerCurve *trigger, TriggerState *state)
{
    if (!trigger->enabled) {
        state->output = 0;
        return;
    }

    uint16_t value = state->input;
    if (!value && !state->output)
        return;

    const Curve *curve = &trigger->curve;
    state->output = curve_is_linear(curve, TRIGGER_LEVEL_FULL, TRIGGER_LEVEL_FULL)
                        ? value
                        : eval_curve(value, curve, true);
}

/* Mouse deltas are in 1/256 pixel units until filter_mouse carries them. */
static inline int32_t mouse_magnitude(uint16_t value, const GyroCurve *gyro, uint8_t *margin)
{
    uint16_t speed = eval_curve(value, &gyro->curve, true);
    if (speed > MOUSE_SPEED_MAX)
        speed = MOUSE_SPEED_MAX;
    /* NULL for X: apply_mouse() has read the margin itself. */
    if (margin)
        *margin = gyro->options.margin;
    return speed;
}

static inline int32_t mouse_speed(int32_t value, const GyroCurve *gyro, uint8_t *margin)
{
    if (value < 0)
        value = -mouse_magnitude(-value, gyro, margin);
    else if (value > 0)
        value = mouse_magnitude(value, gyro, margin);
    return value;
}

static inline void apply_mouse(const GyroCurve *gyro, GyroState *state, int32_t x)
{
    /* Screen Y increases downward. */
    if (gyro->invert.x)
        x = -x;
    int32_t y = state->sample.y;
    if (!gyro->invert.y)
        y = -y;

    int32_t dx = mouse_speed(x, gyro, NULL);
    uint8_t margin = gyro->options.margin;
    state->dx = filter_mouse(dx, &state->fraction[0], &state->position[0], &state->center[0],
                             margin ? margin << MARGIN_SHIFT : 1);

    /* A zero Y sample reuses the margin read for X. */
    int32_t dy = mouse_speed(y, gyro, &margin);
    state->dy = filter_mouse(dy, &state->fraction[1], &state->position[1], &state->center[1],
                             margin ? margin << MARGIN_SHIFT : 1);
    state->stick_x = 0;
    state->stick_y = 0;
}

static inline void apply_gyro(const CurveProfile *curves, GyroState *state)
{
    const GyroCurve *gyro = &curves->gyro;
    if (gyro->enabled && gyro->options.target && state->active) {
        int32_t x = state->sample.x;
        if (gyro->options.target == GYRO_TO_MOUSE) {
            apply_mouse(gyro, state, x);
        } else {
            bool clamp = false;
            if (gyro->options.target == GYRO_TO_LEFT)
                clamp = curves->left.options.clamp;
            else if (gyro->options.target == GYRO_TO_RIGHT)
                clamp = curves->right.options.clamp;

            radial(&gyro->curve, (int16_t)x, state->sample.y, clamp, gyro->invert.x, gyro->invert.y,
                   &state->stick_x, &state->stick_y);
            state->dx = 0;
            state->dy = 0;
        }
    } else if (state->dx || state->dy || state->stick_x || state->stick_y || state->fraction[0] ||
               state->fraction[1] || state->position[0] || state->position[1] || state->center[0] ||
               state->center[1]) {
        state->dx = 0;
        state->dy = 0;
        state->stick_x = 0;
        state->stick_y = 0;
        state->fraction[0] = state->fraction[1] = 0;
        state->position[0] = state->position[1] = 0;
        state->center[0] = state->center[1] = 0;
    }
}

static inline void write_gyro(const GyroCurve *gyro, const GyroState *state, FrameResult *out)
{
    if (gyro->enabled && gyro->options.target) {
        uint8_t target = gyro->options.target;
        if (target == GYRO_TO_MOUSE) {
            out->extra.has_mouse = 1;
            out->extra.mouse.dx = state->dx;
            out->extra.mouse.dy = state->dy;
        } else if (target == GYRO_TO_LEFT) {
            out->sticks[AXIS_LX] = clamp_axis(out->sticks[AXIS_LX] + state->stick_x);
            out->sticks[AXIS_LY] = clamp_axis(out->sticks[AXIS_LY] + state->stick_y);
        } else if (target == GYRO_TO_RIGHT) {
            out->sticks[AXIS_RX] = clamp_axis(out->sticks[AXIS_RX] + state->stick_x);
            out->sticks[AXIS_RY] = clamp_axis(out->sticks[AXIS_RY] + state->stick_y);
        }
    }
}

static inline void apply_feedback(const Curve8 *curve, uint8_t value, uint8_t *out, bool enabled)
{
    if (!enabled) {
        *out = 0;
        return;
    }
    if (!value && !*out)
        return;

    if (!curve8_is_linear(curve))
        value = eval_feedback(value, curve);
    *out = value;
}

static inline void write_feedback(const FeedbackCurves *feedback, const CurveState *state,
                                  FrameResult *out)
{
    if (!feedback->left.enabled && !feedback->right.enabled) {
        if (!feedback->enabled)
            return;
    } else {
        if (feedback->left.enabled)
            out->extra.feedback.left = state->left_out;
        if (feedback->right.enabled)
            out->extra.feedback.right = state->right_out;
    }
    out->extra.feedback.local_left = state->local_left_out;
    out->extra.feedback.local_right = state->local_right_out;
    out->extra.has_feedback = 1;
}

RAM_CODE void transform_axes(const CurveProfile *curves, CurveState *state, FrameResult *out)
{
    apply_stick(&curves->left, &state->left_stick, &out->sticks[AXIS_LX]);
    apply_stick(&curves->right, &state->right_stick, &out->sticks[AXIS_RX]);

    apply_trigger(&curves->lt, &state->lt);
    apply_trigger(&curves->rt, &state->rt);
    if (curves->lt.enabled)
        out->lt = state->lt.output;
    if (curves->rt.enabled)
        out->rt = state->rt.output;

    apply_gyro(curves, &state->gyro);
    write_gyro(&curves->gyro, &state->gyro, out);

    const FeedbackCurves *feedback = &curves->feedback;
    apply_feedback(&feedback->left.curve, state->left, &state->left_out, feedback->left.enabled);
    apply_feedback(&feedback->right.curve, state->right, &state->right_out,
                   feedback->right.enabled);
    apply_feedback(&feedback->local_left, state->local_left, &state->local_left_out, true);
    apply_feedback(&feedback->local_right, state->local_right, &state->local_right_out, true);
    write_feedback(feedback, state, out);
}
