#include "mapping/curves.h"
#include "mapping/layer.h"
#include "mapping/tilt.h"

static inline void layout_curves(void)
{
    SIZE(Curve);
    OFFSET(Curve, points);
    OFFSET(Curve, slope);
    SIZE(Curve8);
    OFFSET(Curve8, end);
    OFFSET(Curve8, points);
    OFFSET(Curve8, slope);
    OFFSET(Curve8, start.y);
    SIZE(CurveIndex);
    OFFSET(CurveIndex, axes);
    OFFSET(CurveIndex, keys);
    SIZE(CurveProfile);
    OFFSET(CurveProfile, feedback.left.curve);
    OFFSET(CurveProfile, feedback.left.enabled);
    OFFSET(CurveProfile, feedback.local_left);
    OFFSET(CurveProfile, feedback.local_right);
    OFFSET(CurveProfile, feedback.right.curve);
    OFFSET(CurveProfile, feedback.right.enabled);
    OFFSET(CurveProfile, gyro);
    OFFSET(CurveProfile, gyro.curve);
    OFFSET(CurveProfile, gyro.curve.count);
    OFFSET(CurveProfile, gyro.enabled);
    OFFSET(CurveProfile, gyro.invert);
    OFFSET(CurveProfile, gyro.keys);
    OFFSET(CurveProfile, gyro.options);
    OFFSET(CurveProfile, gyro.options.target);
    OFFSET(CurveProfile, left.curve);
    OFFSET(CurveProfile, left.options);
    OFFSET(CurveProfile, left.options.enabled);
    OFFSET(CurveProfile, left.options.invert_x);
    OFFSET(CurveProfile, lt.curve);
    OFFSET(CurveProfile, lt.enabled);
    OFFSET(CurveProfile, lt.raw);
    OFFSET(CurveProfile, right.curve);
    OFFSET(CurveProfile, right.options);
    OFFSET(CurveProfile, right.options.clamp);
    OFFSET(CurveProfile, right.options.enabled);
    OFFSET(CurveProfile, rt.curve);
    OFFSET(CurveProfile, rt.enabled);
    OFFSET(CurveProfile, rt.raw);
    OFFSET(CurveState, gyro.active);
    OFFSET(CurveState, gyro.fraction);
    OFFSET(CurveState, gyro.sample);
    OFFSET(CurveState, gyro.stick_x);
    OFFSET(CurveState, left);
    OFFSET(CurveState, left_stick);
    OFFSET(CurveState, lt.output);
    SIZE(GyroCurve);
    OFFSET(GyroCurve, invert);
    OFFSET(GyroCurve, keys);
    OFFSET(GyroCurve, options.target);
    OFFSET(MappingInput, accel);
    OFFSET(MappingInput, buttons);
    OFFSET(MappingInput, sticks);
    OFFSET(MappingLayer, sticks);
    OFFSET(MappingLayer, triggers);
    SIZE(TriggerZones);
    SIZE(FrameResult);
    OFFSET(FrameResult, extra.feedback);
    OFFSET(FrameResult, extra.has_feedback);
    OFFSET(FrameResult, extra.has_mouse);
    OFFSET(FrameResult, lt);
    OFFSET(FrameResult, extra.mouse.dx);
    OFFSET(FrameResult, sticks);
    SIZE(Point);
    SIZE(Point8);
    SIZE(TiltMapping);
    OFFSET(TiltMapping, mouse);
    OFFSET(TiltMapping, tilt);
}
