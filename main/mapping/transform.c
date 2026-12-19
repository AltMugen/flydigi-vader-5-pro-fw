#include "curves.h"
#include <stdbool.h>
#include "input/axis_math.h"
#include "startup/ram_calls.h"

FLASH_CALL(profile_begin);
FLASH_CALL(profile_end);
FLASH_CALL(filter_mouse);

/* The weights preserve fall-through paths and block order in GCC 12. */
#define EXPECT(condition, p) __builtin_expect_with_probability(!!(condition), 1, p)

enum MotionTarget {
    MOTION_LEFT = 1,
    MOTION_RIGHT,
    MOTION_MOUSE
};

static inline int16_t axis_direction(int16_t value, bool invert)
{
    if (!invert)
        return value;
    return value == INT16_MIN ? INT16_MAX : -value;
}

/* Scale both components by the same Q12 factor. The curve still sees
 * radius zero, but the center has no direction to project onto. */
static inline void radial(const Curve *curve, int16_t x, int16_t y, bool clamp,
                          bool invert_x, bool invert_y, int16_t *out_x, int16_t *out_y)
{
    uint32_t length_squared = (uint32_t)(x * x) + (uint32_t)(y * y);
    uint32_t radius = 0;
    if (EXPECT(length_squared != 0, 0.65))
        radius = integer_sqrt(length_squared);

    uint16_t mapped = ram_eval_curve(radius, curve, clamp);
    int32_t dx = 0, dy = 0;

    if (radius) {
        uint32_t scale = ((uint32_t)mapped << 12) / radius;
        dx = ((int64_t)x * scale) >> 12;
        dy = ((int64_t)y * scale) >> 12;
    }

    if (invert_x)
        dx = -dx;
    if (invert_y)
        dy = -dy;

    if (dx < INT16_MIN)
        dx = INT16_MIN;
    if (dy < INT16_MIN)
        dy = INT16_MIN;
    if (dx > INT16_MAX)
        dx = INT16_MAX;
    if (dy > INT16_MAX)
        dy = INT16_MAX;

    *out_x = dx;
    *out_y = dy;
}

static inline void map_stick(const StickCurve *stick, const AxisPair *input,
                             int16_t *out_x, int16_t *out_y)
{
    const Curve *curve = &stick->curve;
    const StickOptions *options = &stick->options;

    if (EXPECT(!options->clamp, 0.55)
        && EXPECT(!curve->start.x && !curve->start.y, 0.65)
        && EXPECT(curve->end.x == INT16_MAX && curve->end.y == INT16_MAX, 0.26)
        && !curve->count) {
        *out_x = axis_direction(input->x, options->invert_x);
        *out_y = axis_direction(input->y, options->invert_y);
    } else {
        radial(curve, input->x, input->y, options->clamp,
               options->invert_x, options->invert_y, out_x, out_y);
    }
}

static inline void apply_stick(const StickCurve *stick, StickState *state, int16_t dest[2])
{
    if (EXPECT(stick->options.enabled, 0.53)) {
        map_stick(stick, &state->input, &state->output.x, &state->output.y);
        int16_t x = state->output.x, y = state->output.y;
        dest[0] = x;
        dest[1] = y;
    }
}

static inline void apply_trigger(const TriggerCurve *trigger, TriggerState *state)
{
    if (EXPECT(!trigger->enabled, 0.41)) {
        state->output = 0;
        return;
    }

    uint16_t value = state->input;
    if (EXPECT(!value && !state->output, 0.37))
        return;

    const Curve *curve = &trigger->curve;
    bool linear = EXPECT(!curve->start.x && !curve->start.y &&
                         curve->end.x == 1023 && curve->end.y == 1023, 0.60);
    state->output = linear && !curve->count ? value : ram_eval_curve(value, curve, 1);
}

/* Mouse deltas are in 1/256 pixel units until filter_mouse carries them. */
static inline int32_t mouse_magnitude(uint16_t value, const GyroCurve *gyro, uint8_t *margin)
{
    uint16_t speed = ram_eval_curve(value, &gyro->curve, 1);
    if (speed > (INT8_MAX << 8))
        speed = INT8_MAX << 8;
    if (margin)
        *margin = gyro->options.margin;
    return speed;
}

static inline int32_t mouse_speed(int32_t value, const GyroCurve *gyro, uint8_t *margin)
{
    if (EXPECT(value < 0, 0.25))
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
    state->dx = filter_mouse(dx, &state->fraction[0], &state->position[0],
                             &state->center[0], margin ? margin << 4 : 1);

    /* A zero Y sample reuses the margin read for X. */
    int32_t dy = mouse_speed(y, gyro, &margin);
    state->dy = filter_mouse(dy, &state->fraction[1], &state->position[1],
                             &state->center[1], margin ? margin << 4 : 1);
    state->stick_x = 0;
    state->stick_y = 0;
}

static inline void apply_gyro(const GyroCurve *gyro, GyroState *state)
{
    if (gyro->enabled && gyro->options.target && state->active) {
        int32_t x = state->sample.x;
        if (EXPECT(gyro->options.target == MOTION_MOUSE, 0.41)) {
            apply_mouse(gyro, state, x);
        } else {
            bool clamp = false;
            if (gyro->options.target == MOTION_LEFT)
                clamp = curves.left.options.clamp;
            else if (gyro->options.target == MOTION_RIGHT)
                clamp = curves.right.options.clamp;

            radial(&gyro->curve, x, state->sample.y, clamp, gyro->invert.x, gyro->invert.y,
                   &state->stick_x, &state->stick_y);
            state->dx = 0;
            state->dy = 0;
        }
    } else if (EXPECT(state->dx || state->dy || state->stick_x || state->stick_y ||
                      state->fraction[0] || state->fraction[1] || state->position[0] ||
                      state->position[1] || state->center[0] || state->center[1], 0.3)) {
        state->dx = 0;
        state->dy = 0;
        state->stick_x = 0;
        state->stick_y = 0;
        state->fraction[0] = state->fraction[1] = 0;
        state->position[0] = state->position[1] = 0;
        state->center[0] = state->center[1] = 0;
    }
}

static inline void write_gyro(MappingResult *out)
{
    if (curves.gyro.enabled && curves.gyro.options.target) {
        uint8_t target = curves.gyro.options.target;
        if (target == MOTION_MOUSE) {
            out->has_mouse = 1;
            out->mouse.dx = axes.gyro.dx;
            out->mouse.dy = axes.gyro.dy;
        } else if (target == MOTION_LEFT) {
            out->sticks[0] = clamp_axis(out->sticks[0] + axes.gyro.stick_x);
            out->sticks[1] = clamp_axis(out->sticks[1] + axes.gyro.stick_y);
        } else if (target == MOTION_RIGHT) {
            out->sticks[2] = clamp_axis(out->sticks[2] + axes.gyro.stick_x);
            out->sticks[3] = clamp_axis(out->sticks[3] + axes.gyro.stick_y);
        }
    }
}

enum FeedbackChannel { FEEDBACK_OFF, FEEDBACK_GRIP, FEEDBACK_LOCAL };

static inline void apply_feedback(const Curve8 *curve, uint8_t value, uint8_t *out,
                                  enum FeedbackChannel channel)
{
    bool local = channel == FEEDBACK_LOCAL;

    if (EXPECT(channel == FEEDBACK_OFF, 0.4)) {
        *out = 0;
        return;
    }
    if (!value && !*out)
        return;

    /* GCC lays out the linear fast path differently for the local motors. */
    bool linear = (!curve->start.x && !curve->start.y) &&
                  (curve->end.x == 255 && curve->end.y == 255);
    if (!(local ? EXPECT(linear, 0.42) : linear) || curve->count)
        value = ram_eval_feedback(value, curve);
    *out = value;
}

static inline void write_feedback(const FeedbackCurves *feedback, MappingResult *out)
{
    if (!feedback->left.enabled && !feedback->right.enabled) {
        if (EXPECT(!feedback->enabled, 0.55))
            return;
    } else {
        if (feedback->left.enabled)
            out->feedback.left = axes.left_out;
        if (feedback->right.enabled)
            out->feedback.right = axes.right_out;
    }
    out->feedback.local_left = axes.local_left_out;
    out->feedback.local_right = axes.local_right_out;
    out->has_feedback = 1;
}

void ram_transform_axes(MappingResult *out)
{
    if (!out)
        return;

    profile_begin(23);
    apply_stick(&curves.left, &axes.left_stick, &out->sticks[0]);
    apply_stick(&curves.right, &axes.right_stick, &out->sticks[2]);
    profile_end(23);

    profile_begin(24);
    apply_trigger(&curves.lt, &axes.lt);
    apply_trigger(&curves.rt, &axes.rt);
    if (curves.lt.enabled)
        out->lt = axes.lt.output;
    if (curves.rt.enabled)
        out->rt = axes.rt.output;
    profile_end(24);

    apply_gyro(&curves.gyro, &axes.gyro);
    write_gyro(out);

    profile_begin(9);
    const FeedbackCurves *feedback = &curves.feedback;
    apply_feedback(&feedback->left.curve, axes.left, &axes.left_out,
                   feedback->left.enabled ? FEEDBACK_GRIP : FEEDBACK_OFF);
    apply_feedback(&feedback->right.curve, axes.right, &axes.right_out,
                   feedback->right.enabled ? FEEDBACK_GRIP : FEEDBACK_OFF);
    apply_feedback(&feedback->local_left, axes.local_left, &axes.local_left_out,
                   FEEDBACK_LOCAL);
    apply_feedback(&feedback->local_right, axes.local_right, &axes.local_right_out,
                   FEEDBACK_LOCAL);
    write_feedback(feedback, out);
    profile_end(9);
}
