#ifndef MAIN_GYRO_H
#define MAIN_GYRO_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int32_t bias_q8[3], startup_sum[3], sum[3];
    int16_t minimum[3], maximum[3];
    uint32_t stable_ms;
    uint16_t startup_count, startup_ms, count, elapsed_ms, adjustments;
    bool ready;       /* there is a bias, learned or loaded */
    bool changed;     /* a bias was learned and gyro_take_change() has not taken it yet */
    bool reported;    /* the first learned bias has been announced; later ones are not */
    bool calibrating; /* between gyro_begin() and gyro_end() */
    bool complete;    /* a bias was learned since gyro_begin() */
} GyroCalibration;

/* The bias is held in gyro counts with GYRO_Q fractional bits, so that an
 * average over many samples keeps what a whole count would lose. */
enum { GYRO_Q = 8, GYRO_ONE = 1 << GYRO_Q };

/* Back to whole counts, rounding half away from zero. */
static inline int16_t gyro_round(int32_t value)
{
    if (value >= 0)
        return (int16_t)((value + GYRO_ONE / 2) >> GYRO_Q);
    return (int16_t)-((GYRO_ONE / 2 - value) >> GYRO_Q);
}

void gyro_reset(GyroCalibration *gyro);
bool gyro_ready(const GyroCalibration *gyro);
void gyro_offsets(const GyroCalibration *gyro, int16_t *bias, int16_t *accel);
void gyro_load(GyroCalibration *gyro, const int16_t *bias, const int16_t *accel);
bool gyro_take_change(GyroCalibration *gyro);
uint16_t gyro_adjustments(const GyroCalibration *gyro);
void gyro_begin(GyroCalibration *gyro);
void gyro_end(GyroCalibration *gyro);
bool gyro_complete(const GyroCalibration *gyro);
void gyro_process(GyroCalibration *gyro, const int16_t *raw, const int16_t *accel,
                  int16_t *filtered, int16_t *out_accel, uint16_t ms);

#endif
