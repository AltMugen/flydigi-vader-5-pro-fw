#include "curves.h"
#include <string.h>

static inline void linear_curve(Curve8 *curve)
{
    curve->start.x = 0;
    curve->start.y = 0;
    curve->end.x = 255;
    curve->end.y = 255;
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
    raw.end.x = 255;
    raw.end.y = 255;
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

void curve_tick(CurveState *state)
{
}
