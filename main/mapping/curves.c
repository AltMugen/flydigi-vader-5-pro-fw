#include "mapping/curves.h"
#include "mapping/curve_profile.h"
#include "mapping/pad_keys.h"
#include "mapping/runtime.h"
#include "mapping/transform.h"
#include "base/util.h"
#include <stdbool.h>
#include <string.h>

static struct {
    /* The curves of the loaded profile. curves_configure() replaces them. */
    CurveProfile profile;
    /* What the curves need, worked out whenever they change. Only gyro is
     * read. */
    CurveIndex index;
    /* The inputs and outputs of the last pass and what the gyro carries from
     * one pass to the next. process_curves() writes the inputs,
     * transform_axes() the outputs; reset_curves() clears the gyro. */
    CurveState state;
    uint32_t time; /* milliseconds of the passes so far; process_curves() adds to it */
} curves;

/* Start over from the default curves, with nothing carried from a pass.
 * engine_reset() calls this before it lets the engine step, so
 * process_curves() never runs without it. */
void curves_init(void)
{
    memset(&curves, 0, sizeof curves);
    default_curves(&curves.profile);
    index_curves(&curves.profile, &curves.index);
}

void reset_curves(void)
{
    memset(&curves.state.gyro, 0, sizeof curves.state.gyro);
}

void curves_configure(const CurveProfile *profile)
{
    curves.profile = *profile;
    index_curves(&curves.profile, &curves.index);
}

const CurveProfile *curves_profile(void)
{
    return &curves.profile;
}

void curves_gyro_stick(Side side, int16_t axes[2])
{
    GyroTarget target = side == LEFT ? GYRO_TO_LEFT : GYRO_TO_RIGHT;
    axes[0] = 0;
    axes[1] = 0;
    if (curves.profile.gyro.enabled && curves.profile.gyro.options.target == target) {
        axes[0] = curves.state.gyro.stick_x;
        axes[1] = curves.state.gyro.stick_y;
    }
}

/* The rate an axis selector names; none, or a selector out of range, gives 0. */
static int16_t read_axis(const MappingInput *input, uint8_t axis)
{
    if (axis < GYRO_AXIS_0 || axis > GYRO_AXIS_2)
        return 0;
    return input->gyro[axis - GYRO_AXIS_0];
}

/* Copy what the curves shape from this sample into their state. The gyro's
 * rates are zero unless its curve is in use. */
static void update_curve_state(const MappingInput *input, AxisPair gyro, uint32_t time)
{
    CurveState *state = &curves.state;
    state->left_stick.input = (AxisPair){input->sticks[AXIS_LX], input->sticks[AXIS_LY]};
    state->right_stick.input = (AxisPair){input->sticks[AXIS_RX], input->sticks[AXIS_RY]};
    state->lt.input = input->lt;
    state->rt.input = input->rt;
    state->gyro.sample = gyro;
    state->left = input->left;
    state->right = input->right;
    state->local_left = input->local_left;
    state->local_right = input->local_right;
    state->time = time;
}

void process_curves(MappingRuntime *rt, const MappingInput *input, FrameResult *out,
                    uint32_t elapsed)
{
    curves.time += elapsed;
    AxisPair rates = {0, 0};
    if (curves.index.gyro) {
        rates.x = read_axis(input, curves.profile.gyro.options.axis_x);
        rates.y = read_axis(input, curves.profile.gyro.options.axis_y);
    }
    update_curve_state(input, rates, curves.time);
    if (curves.index.gyro)
        select_curve_input(button_down, rt, input);
    transform_axes(&curves.profile, &curves.state, out);
}

/* A trigger that gates the gyro counts as a key, and rt keeps its hysteresis. */
void select_curve_input(KeyReader read, MappingRuntime *rt, const MappingInput *input)
{
    const GyroCurve *gyro = &curves.profile.gyro;
    GyroState *state = &curves.state.gyro;
    bool active = false;
    if (!gyro->enabled || !gyro->options.target) {
        state->active = false;
        return;
    }

    for (unsigned i = 0; i < ARRAY_SIZE(gyro->keys); ++i) {
        const MotionKey *key = &gyro->keys[i];
        bool down = false;
        bool valid = read && input && key->key != UINT8_MAX && key->key < KEY_COUNT;
        if (valid)
            down = read(rt, input, key->key);

        if (key->mode == 1) {
            if (down && !state->previous[i])
                state->latched[i] = !state->latched[i];
            if (!active)
                active = state->latched[i];
        } else if (!active && valid) {
            active = down;
        }
        state->previous[i] = down;
    }
    state->active = active;
}

/* Inside the window the position creeps back to the center by this share of
 * the margin on each report. The divisor is the factory image's. */
enum { RECENTER_DIVISOR = 48 };

static bool fits_mouse_report(int32_t pixels)
{
    if (pixels >= INT8_MIN)
        return pixels <= INT8_MAX;
    return false;
}

int8_t filter_mouse(int32_t delta, int32_t *fraction, int32_t *position, int32_t *center,
                    uint32_t margin)
{
    int32_t current = *position + delta;
    *position = current;
    int32_t anchor = *center;
    int32_t low = anchor - (int32_t)margin;
    int32_t high = anchor + (int32_t)margin;
    int32_t movement = 0;

    if (current < low || current > high) {
        /* Only the part outside the window moves both it and the cursor. */
        int32_t edge = current < low ? low : high;
        movement = current - edge;
        *center += movement;
    } else {
        int32_t step = (int32_t)(margin / RECENTER_DIVISOR);
        step = step > 1 ? step : 1;
        int32_t drift = current - anchor;
        int32_t negative = -step;
        if (drift > step)
            *position = current - step;
        else if (drift < negative)
            *position = current + step;
        else
            *position = anchor;
    }

    /* Keep 1/256 pixel units between reports. Discard the carry on saturation. */
    int32_t sum = *fraction + movement;
    int32_t pixels = sum < 0 ? -((-sum) >> MOUSE_FRACTION_BITS) : sum >> MOUSE_FRACTION_BITS;
    *fraction = sum - pixels * (1 << MOUSE_FRACTION_BITS);
    if (!fits_mouse_report(pixels)) {
        *fraction = 0;
        pixels = pixels < 0 ? INT8_MIN : INT8_MAX;
    }
    return (int8_t)pixels;
}

static inline void linear_curve(Curve8 *curve)
{
    curve->start.x = 0;
    curve->start.y = 0;
    curve->end.x = UINT8_MAX;
    curve->end.y = UINT8_MAX;
    curve->count = 0;
    calc_slopes8(curve);
}

static inline void init_trigger(TriggerCurve *trigger)
{
    trigger->enabled = true;
    linear_curve(&trigger->raw);
    expand_trigger_curve(&trigger->raw, &trigger->curve);
}

void init_lt_curve(TriggerCurve *lt)
{
    init_trigger(lt);
}

void init_rt_curve(TriggerCurve *rt)
{
    init_trigger(rt);
}

void init_gyro_curve(GyroCurve *gyro)
{
    gyro->enabled = true;
    gyro->invert.x = 0;
    gyro->invert.y = 0;
    const GyroOptions options = {
        .target = GYRO_TO_RIGHT, .axis_x = GYRO_AXIS_0, .axis_y = GYRO_AXIS_1, .margin = 32};
    memcpy(&gyro->options, &options, sizeof(options));

    gyro->keys[0].mode = 0;
    gyro->keys[0].key = 18;
    for (unsigned i = 1; i < ARRAY_SIZE(gyro->keys); ++i) {
        gyro->keys[i].mode = 0;
        gyro->keys[i].key = UINT8_MAX;
    }

    Curve8 raw;
    raw.start.x = 2;
    raw.start.y = 0;
    raw.end.x = UINT8_MAX;
    raw.end.y = UINT8_MAX;
    raw.count = 0;
    calc_slopes8(&raw);
    set_gyro_curve(&raw, &gyro->curve, gyro->options.target);
}

void init_local_left(FeedbackCurves *feedback)
{
    linear_curve(&feedback->local_left);
}

void init_local_right(FeedbackCurves *feedback)
{
    linear_curve(&feedback->local_right);
}

void init_grip_left(FeedbackCurves *feedback)
{
    feedback->left.enabled = true;
    linear_curve(&feedback->left.curve);
}

void init_grip_right(FeedbackCurves *feedback)
{
    feedback->right.enabled = true;
    linear_curve(&feedback->right.curve);
}

void init_feedback_curves(FeedbackCurves *feedback)
{
    feedback->enabled = true;
    init_local_left(feedback);
    init_local_right(feedback);
    init_grip_left(feedback);
    init_grip_right(feedback);
}

static inline void init_stick(StickCurve *stick)
{
    stick->options = (StickOptions){.enabled = true};
    Curve8 raw;
    linear_curve(&raw);
    expand_stick_curve(&raw, &stick->curve);
}

void default_curves(CurveProfile *profile)
{
    init_stick(&profile->left);
    init_stick(&profile->right);
    init_lt_curve(&profile->lt);
    init_rt_curve(&profile->rt);
    init_gyro_curve(&profile->gyro);
    init_feedback_curves(&profile->feedback);
}
