#ifndef MAIN_MAPPING_CURVES_H
#define MAIN_MAPPING_CURVES_H

#include "mapping/curve.h"
#include "mapping/engine_io.h"
#include "mapping/format.h"
#include "mapping/runtime_state.h"
#include "base/side.h"

typedef struct {
    bool invert_x, invert_y, clamp, enabled;
} StickOptions;

typedef struct {
    Curve curve;
    StickOptions options;
} StickCurve;

typedef struct {
    Curve8 raw;
    Curve curve;
    bool enabled;
} TriggerCurve;

/* What the gyro's rates drive. A profile stores it as the target byte of the
 * gyro record. */
typedef enum { GYRO_TO_NOTHING, GYRO_TO_LEFT, GYRO_TO_RIGHT, GYRO_TO_MOUSE } GyroTarget;

/* Which of the three rates in MappingInput.gyro drives an axis of the gyro's
 * output: GYRO_AXIS_0 to GYRO_AXIS_2 select gyro[0] to gyro[2]. A profile
 * stores it in the axis bytes of the gyro record, where zero selects nothing. */
typedef enum { GYRO_AXIS_NONE, GYRO_AXIS_0, GYRO_AXIS_1, GYRO_AXIS_2 } GyroAxis;

typedef struct {
    uint8_t target;         /* a GyroTarget */
    uint8_t axis_x, axis_y; /* GyroAxis each */
    uint8_t margin;
} GyroOptions;

typedef struct {
    uint8_t x, y;
} GyroInversion;

/* How many keys can switch the gyro curve on. */
enum { GYRO_KEYS = 4 };

typedef struct {
    Curve curve;
    GyroInversion invert;
    GyroOptions options;
    MotionKey keys[GYRO_KEYS];
    bool enabled;
} GyroCurve;

typedef struct {
    Curve8 curve;
    bool enabled;
} GripCurve;

typedef struct {
    Curve8 local_left, local_right;
    GripCurve left, right;
    bool enabled;
} FeedbackCurves;

typedef struct {
    StickCurve left, right;
    TriggerCurve lt, rt;
    GyroCurve gyro;
    FeedbackCurves feedback;
} CurveProfile;

typedef struct {
    uint8_t axes, custom_axes, motors, custom_motors;
    uint8_t gyro;
    GyroOptions options;
    uint32_t keys;
    uint8_t slots, custom_gyro, flags;
} CurveIndex;

typedef struct {
    int16_t x, y;
} AxisPair;

typedef struct {
    AxisPair sample;
    int8_t dx, dy;
    int16_t stick_x, stick_y;
    bool active, latched[GYRO_KEYS], previous[GYRO_KEYS];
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
} CurveState;

/* The gyro's mouse speed and the remainder kept between reports are in
 * 1/256 pixel. */
enum { MOUSE_FRACTION_BITS = 8 };

typedef bool (*KeyReader)(MappingRuntime *rt, const MappingInput *input, uint8_t key);

void curves_init(void);
void reset_curves(void);
/* Takes the curves the loader read. */
void curves_configure(const CurveProfile *profile);
/* The curves in use: those of the loaded profile, or the defaults. */
const CurveProfile *curves_profile(void);
/* What the gyro alone gives a stick in this sample: zeros when it drives
 * something else. */
void curves_gyro_stick(Side side, int16_t axes[2]);
void default_curves(CurveProfile *profile);
void init_lt_curve(TriggerCurve *lt);
void init_rt_curve(TriggerCurve *rt);
void init_gyro_curve(GyroCurve *gyro);
void init_local_left(FeedbackCurves *feedback);
void init_local_right(FeedbackCurves *feedback);
void init_grip_left(FeedbackCurves *feedback);
void init_grip_right(FeedbackCurves *feedback);
void init_feedback_curves(FeedbackCurves *feedback);
void process_curves(MappingRuntime *rt, const MappingInput *input, FrameResult *out);
void select_curve_input(KeyReader read, MappingRuntime *rt, const MappingInput *input);
int8_t filter_mouse(int32_t delta, int32_t *fraction, int32_t *position, int32_t *center,
                    uint32_t margin);

#endif
