#ifndef MAIN_MAPPING_CURVES_H
#define MAIN_MAPPING_CURVES_H

#include "curve.h"
#include "runtime.h"

typedef struct {
    _Bool invert_x, invert_y, clamp, enabled;
} StickOptions;

typedef struct {
    Curve curve;
    StickOptions options;
} StickCurve;

typedef struct {
    Curve8 raw;
    Curve curve;
    _Bool enabled;
} TriggerCurve;

typedef struct {
    uint8_t target, axis_x, axis_y, margin;
} MotionOptions;

typedef struct {
    uint8_t x, y;
} MotionInversion;

typedef struct {
    Curve curve;
    MotionInversion invert;
    MotionOptions options;
    MotionKey keys[4];
    _Bool enabled;
} GyroCurve;

typedef struct {
    Curve8 curve;
    _Bool enabled;
} GripCurve;

typedef struct {
    Curve8 local_left, local_right;
    GripCurve left, right;
    _Bool enabled;
} FeedbackCurves;

typedef struct {
    StickCurve left, right;
    TriggerCurve lt, rt;
    GyroCurve gyro;
    FeedbackCurves feedback;
} CurveProfile;

typedef struct {
    uint8_t axes, custom_axes, motors, custom_motors;
    uint8_t motion;
    MotionOptions options;
    uint32_t keys;
    uint8_t slots, custom_motion, flags;
} CurveIndex;

typedef struct {
    int16_t x, y;
} AxisPair;

typedef struct {
    AxisPair sample;
    int8_t dx, dy;
    int16_t stick_x, stick_y;
    _Bool active, latched[4], previous[4];
    int32_t fraction[2], position[2], center[2];
} GyroState;

typedef struct {
    AxisPair input, output;
} StickState;

typedef struct {
    uint16_t input, output;
} TriggerState;

typedef struct {
    StickState left_stick, right_stick;
    TriggerState lt, rt;
    GyroState gyro;
    uint8_t left, right, local_left, local_right;
    uint8_t local_left_out, local_right_out, left_out, right_out;
    uint32_t time;
} CurveState;

_Static_assert(sizeof(CurveProfile) == 348, "curve profile");
_Static_assert(sizeof(CurveIndex) == 20, "curve index");
_Static_assert(sizeof(CurveState) == 80, "analog state");

extern CurveProfile curves;
extern CurveIndex curve_index;
extern CurveState axes;

typedef _Bool (*KeyReader)(const MappingInput *input, uint8_t key);

int load_curves(const uint8_t *data, uint32_t offset, uint32_t size);
void reset_curves(void);
void default_curves(CurveProfile *profile);
void index_curves(void);
void init_lt_curve(TriggerCurve *lt);
void init_rt_curve(TriggerCurve *rt);
void init_motion_curve(GyroCurve *gyro);
void init_local_left(FeedbackCurves *feedback);
void init_local_right(FeedbackCurves *feedback);
void init_grip_left(FeedbackCurves *feedback);
void init_grip_right(FeedbackCurves *feedback);
void init_feedback_curves(FeedbackCurves *feedback);
void curve_tick(CurveState *state);
void update_curve_state(int16_t lx, int16_t ly, int16_t rx, int16_t ry, uint16_t lt, uint16_t rt,
                        const AxisPair *gyro, uint8_t left, uint8_t right, uint8_t local_left,
                        uint8_t local_right, uint32_t time);
void select_curve_input(KeyReader read, const MappingInput *input);
void transform_axes(MappingResult *out);
int8_t filter_mouse(int32_t delta, int32_t *fraction, int32_t *position, int32_t *center,
                    uint32_t margin);

#endif
