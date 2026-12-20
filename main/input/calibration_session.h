#ifndef MAIN_CALIBRATION_SESSION_H
#define MAIN_CALIBRATION_SESSION_H

#include "input/gyro.h"
#include "input/inputs.h"
#include "input/stick.h"
#include "input/triggers.h"
#include <stdbool.h>

/* Which controls have shown enough travel during a session, one bit each.
 * The axes come in the order of the sticks array: bit n is axis n. */
typedef enum {
    COVERED_LX = 1 << 0,
    COVERED_LY = 1 << 1,
    COVERED_RX = 1 << 2,
    COVERED_RY = 1 << 3,
    COVERED_LT = 1 << 4,
    COVERED_RT = 1 << 5,
    COVERED_ALL = 0x3f
} Coverage;

/* Whether a session runs and who started it. While one runs the sticks and
 * triggers are measured and not shaped. */
typedef enum {
    CAL_IDLE,
    CAL_USER,   /* started by the shortcut or the host, ends by request or by timeout */
    CAL_FACTORY /* started by the factory test, also calibrates the gyro and reports */
} CalibrationMode;

/* What the request functions ask the next update for, in the order the
 * update looks at them. */
typedef enum {
    CAL_REQUEST_CANCEL,
    CAL_REQUEST_FACTORY_BEGIN,
    CAL_REQUEST_FACTORY_END,
    CAL_REQUEST_TOGGLE, /* begin a user's session, or accept the one that runs */
    CAL_REQUEST_END,
    CAL_REQUEST_COUNT
} CalibrationRequest;

/* One calibration session and the requests that start and end it. Only
 * calibration_session.c has one; the type is here for the tests, which find
 * its fields by name. */
typedef struct {
    CalibrationMode mode;
    uint32_t remaining_ms; /* until a session nobody ends is cancelled */
    /* The lowest and highest raw reading of each trigger in this session. */
    uint16_t lt_min, lt_max, rt_min, rt_max;
    uint8_t coverage;         /* Coverage bits */
    uint8_t center_logged[4]; /* the trace has shown this axis's new center */
    /* The gyro bias from before the session, for a session that is
     * cancelled. accel is always zero: gyro_offsets() fills it so. */
    int16_t bias[3], accel[3];
    /* The same for a factory run, which starts the gyro from no bias, and
     * whether there was a bias at all. */
    int16_t saved_bias[3], saved_accel[3];
    uint8_t had_bias;
    /* Set by the request functions and taken by the update. Each request is
     * a byte of its own and not a bit of a mask, so that setting one is a
     * single store and cannot lose another. */
    volatile bool requested[CAL_REQUEST_COUNT];
} CalibrationSession;

/* What the per-sample pipeline keeps from one sample to the next. A session
 * works on the same sticks and gyro, and calibration.c loads and saves them,
 * so the two files share this one. */
typedef struct {
    StickCalibration sticks;
    GyroCalibration gyro;
    TriggerGuard guard;
    TriggerStops stops;
    uint8_t gyro_saved; /* the first bias learned at rest has been saved */
    /* The buttons of the previous sample, to tell activity by a change, and
     * whether there was a previous sample. */
    uint32_t previous_buttons;
    uint8_t buttons_seen;
} AxisState;

extern AxisState axis_state;

void calibration_session_init(void);
bool calibration_active(void);

/* Each of these asks for something that the next update carries out.
 * request_calibration() begins a user's session, or ends and accepts the
 * one that is running. */
void request_calibration(void);
void request_calibration_end(void);
void request_factory_calibration(void);
void request_factory_end(void);
void request_calibration_cancel(void);

/* What the caller tells each update: two settings that shape the sticks. */
typedef struct {
    uint8_t auto_center;
    bool clamp_left, clamp_right;
} CalibrationOptions;

void calibration_update(uint16_t ms, Inputs *inputs, const CalibrationOptions *options);

#endif
