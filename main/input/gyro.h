#ifndef MAIN_GYRO_H
#define MAIN_GYRO_H

#include <stdint.h>

typedef struct {
    int32_t bias_q8[3], startup_sum[3], sum[3];
    int16_t minimum[3], maximum[3];
    uint32_t stable_ms;
    uint16_t startup_count, startup_ms, count, elapsed_ms, adjustments;
    uint8_t ready, changed, reported, calibrating, complete;
} GyroCalibration;

static inline int16_t gyro_round(int32_t value)
{
    if (value >= 0)
        return (int16_t)((value + 128) >> 8);
    return (int16_t)-((128 - value) >> 8);
}

void gyro_reset(GyroCalibration *gyro);
uint8_t gyro_ready(const GyroCalibration *gyro);
void gyro_offsets(const GyroCalibration *gyro, int16_t *bias, int16_t *accel);
void gyro_load(GyroCalibration *gyro, const int16_t *bias, const int16_t *accel);
uint8_t gyro_take_change(GyroCalibration *gyro);
uint16_t gyro_adjustments(const GyroCalibration *gyro);
void gyro_begin(GyroCalibration *gyro);
void gyro_end(GyroCalibration *gyro);
uint8_t gyro_complete(const GyroCalibration *gyro);
void gyro_process(GyroCalibration *gyro, const int16_t *raw, const int16_t *accel,
                  int16_t *filtered, int16_t *out_accel, uint16_t ms);

#endif
