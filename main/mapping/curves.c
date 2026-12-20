#include "mapping/curves.h"
#include "mapping/curve_profile.h"
#include "mapping/keys.h"
#include "mapping/runtime.h"
#include "mapping/transform.h"
#include <stdbool.h>
#include <string.h>

CurveProfile curves;
CurveIndex curve_index;
CurveState curve_state;
static int curves_ready;
static uint32_t curve_time;

int curves_init(void)
{
    if (curves_ready)
        return 0;
    default_curves(&curves);
    index_curves();
    memset(&curve_state.gyro, 0, sizeof curve_state.gyro);
    curves_ready = 1;
    return 0;
}

void reset_curves(void)
{
    memset(&curve_state.gyro, 0, sizeof curve_state.gyro);
}

static inline int16_t read_axis(const MappingInput *input, uint8_t axis)
{
    if (axis == 1)
        return input->gyro[0];
    if (axis == 2)
        return input->gyro[1];
    if (axis == 3)
        return input->gyro[2];
    return 0;
}

static void update_curve_state(int16_t lx, int16_t ly, int16_t rx, int16_t ry, uint16_t lt,
                               uint16_t rt, const AxisPair *gyro, uint8_t left, uint8_t right,
                               uint8_t local_left, uint8_t local_right, uint32_t time)
{
    curve_state.left_stick.input.x = lx;
    curve_state.left_stick.input.y = ly;
    curve_state.right_stick.input.x = rx;
    curve_state.right_stick.input.y = ry;
    curve_state.lt.input = lt;
    curve_state.rt.input = rt;
    if (gyro) {
        curve_state.gyro.sample.x = gyro->x;
        curve_state.gyro.sample.y = gyro->y;
    } else {
        curve_state.gyro.sample.x = 0;
        curve_state.gyro.sample.y = 0;
    }
    curve_state.left = left;
    curve_state.right = right;
    curve_state.local_left = local_left;
    curve_state.local_right = local_right;
    curve_state.time = time;
}

int process_curves(const MappingInput *input, MappingResult *out, uint32_t elapsed)
{
    if (!curves_ready)
        curves_init();
    curve_time += elapsed;
    AxisPair motion;
    const AxisPair *gyro = NULL;
    if (curve_index.motion) {
        motion.x = read_axis(input, curves.gyro.options.axis_x);
        motion.y = read_axis(input, curves.gyro.options.axis_y);
        gyro = &motion;
    }
    update_curve_state(input->sticks[0], input->sticks[1], input->sticks[2], input->sticks[3],
                       input->lt, input->rt, gyro, input->left, input->right, input->local_left,
                       input->local_right, curve_time);
    if (curve_index.motion)
        select_curve_input(button_down, input);
    transform_axes(out);
    return 0;
}

void select_curve_input(KeyReader read, const MappingInput *input)
{
    const GyroCurve *gyro = &curves.gyro;
    GyroState *state = &curve_state.gyro;
    _Bool active = 0;
    if (!gyro->enabled || !gyro->options.target) {
        state->active = 0;
        return;
    }

    for (int i = 0; i < 4; ++i) {
        const MotionKey *key = &gyro->keys[i];
        uint8_t down = 0;
        _Bool valid = read && input && key->key != UINT8_MAX && key->key < KEY_COUNT;
        if (valid)
            down = read(input, key->key);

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
    trigger->enabled = 1;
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

void init_motion_curve(GyroCurve *gyro)
{
    gyro->enabled = 1;
    gyro->invert.x = 0;
    gyro->invert.y = 0;
    const MotionOptions options = {.target = 2, .axis_x = 1, .axis_y = 2, .margin = 32};
    memcpy(&gyro->options, &options, sizeof(options));

    gyro->keys[0].mode = 0;
    gyro->keys[0].key = 18;
    for (int i = 1; i < 4; ++i) {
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
    setup_motion_curve(&raw, &gyro->curve, gyro->options.target);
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
    feedback->left.enabled = 1;
    linear_curve(&feedback->left.curve);
}

void init_grip_right(FeedbackCurves *feedback)
{
    feedback->right.enabled = 1;
    linear_curve(&feedback->right.curve);
}

void init_feedback_curves(FeedbackCurves *feedback)
{
    feedback->enabled = 1;
    init_local_left(feedback);
    init_local_right(feedback);
    init_grip_left(feedback);
    init_grip_right(feedback);
}

static inline void init_stick(StickCurve *stick)
{
    stick->options = (StickOptions){0, 0, 0, 1};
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
    init_motion_curve(&profile->gyro);
    init_feedback_curves(&profile->feedback);
}
