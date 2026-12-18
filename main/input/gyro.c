#include "gyro.h"
#include <string.h>

void gyro_reset(GyroCalibration *gyro)
{
    if (gyro)
        memset(gyro, 0, sizeof *gyro);
}

uint8_t gyro_ready(const GyroCalibration *gyro)
{
    return gyro ? gyro->ready : 0;
}

void gyro_offsets(const GyroCalibration *gyro, int16_t *bias, int16_t *accel)
{
    if (!gyro)
        return;
    for (unsigned i = 0; i < 3; ++i) {
        if (bias)
            bias[i] = gyro_round(gyro->bias_q8[i]);
        if (accel)
            accel[i] = 0;
    }
}

void gyro_load(GyroCalibration *gyro, const int16_t *bias, const int16_t *accel)
{
    if (!gyro || !bias)
        return;
    for (unsigned i = 0; i < 3; ++i)
        gyro->bias_q8[i] = bias[i] * 256;
    gyro->ready = 1;
}

uint8_t gyro_take_change(GyroCalibration *gyro)
{
    if (!gyro)
        return 0;
    uint8_t changed = gyro->changed;
    gyro->changed = 0;
    return changed;
}

uint16_t gyro_adjustments(const GyroCalibration *gyro)
{
    return gyro ? gyro->adjustments : 0;
}

void gyro_begin(GyroCalibration *gyro)
{
    if (!gyro)
        return;
    gyro->calibrating = 1;
    gyro->complete = 0;
    gyro->count = 0;
    gyro->stable_ms = 0;
    gyro->elapsed_ms = 0;
}

void gyro_end(GyroCalibration *gyro)
{
    if (!gyro)
        return;
    gyro->calibrating = 0;
    gyro->count = 0;
    gyro->stable_ms = 0;
    gyro->elapsed_ms = 0;
}

uint8_t gyro_complete(const GyroCalibration *gyro)
{
    return gyro ? gyro->complete : 0;
}
