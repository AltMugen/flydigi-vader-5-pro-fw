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

typedef struct {
    StickCalibration sticks;
    GyroCalibration gyro;
    uint16_t lt_min, lt_max, rt_min, rt_max;
    CalibrationMode mode;
    uint32_t remaining_ms;
    int16_t bias[3], accel[3];
    uint8_t coverage; /* Coverage bits */
    uint8_t had_bias;
    int16_t saved_bias[3], saved_accel[3];
    uint8_t center_logged[4];
    uint32_t previous_buttons;
    uint8_t buttons_seen;
    TriggerGuard guard;
    TriggerStops stops;
    uint8_t gyro_saved;
} Calibration;

extern Calibration calibration;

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
