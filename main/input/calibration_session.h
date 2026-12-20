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

typedef struct {
    StickCalibration sticks;
    GyroCalibration gyro;
    uint16_t lt_min, lt_max, rt_min, rt_max;
    uint8_t active;
    uint32_t remaining_ms;
    int16_t bias[3], accel[3];
    uint8_t coverage; /* Coverage bits */
    uint8_t factory, had_bias;
    int16_t saved_bias[3], saved_accel[3];
    uint8_t center_logged[4];
    uint32_t previous_buttons;
    uint8_t buttons_seen;
    TriggerGuard guard;
    TriggerStops stops;
    uint8_t gyro_saved;
} Calibration;

extern Calibration calibration;
extern volatile uint8_t cal_begin, cal_end, factory_begin, factory_end, cal_cancel;

/* What the caller tells each update: two settings that shape the sticks. */
typedef struct {
    uint8_t auto_center;
    bool clamp_left, clamp_right;
} CalibrationOptions;

void calibration_update(uint16_t ms, Inputs *inputs, const CalibrationOptions *options);

#endif
