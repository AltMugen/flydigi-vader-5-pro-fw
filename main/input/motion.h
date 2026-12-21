#ifndef MAIN_INPUT_MOTION_H
#define MAIN_INPUT_MOTION_H

#include "base/frame.h"
#include "input/gyro.h"
#include <stdbool.h>
#include <stdint.h>

/* What the pipeline keeps from one sample to the next. Only motion.c has one;
 * the type is here for the tests, which find its fields by name. */
typedef struct {
    GyroCalibration gyro;
    bool gyro_saved; /* the first bias learned at rest has been saved */
    bool sensor;     /* imu_init() configured the motion sensor */
} MotionState;

/* Configures the motion sensor and answers whether it did. Start-up goes on
 * either way; without the sensor motion_update() is never true. */
bool imu_init(void);
/* Reads the motion sensor and turns its axes to the controller's. */
void imu_sample(int16_t gyro[3], int16_t accel[3]);

/* Forgets the bias and that one was saved. */
void motion_init(void);
/* Corrects one sample into out and lets the bias follow it. True once there
 * is a bias; the sample reads zero until then. Without the sensor it leaves
 * out and the bias as they are and is false. */
bool motion_update(uint16_t ms, const int16_t gyro[3], const int16_t accel[3], Controls *out);

/* The bias in whole counts; accel is filled with zeros. True when there is
 * one. */
bool motion_bias(int16_t bias[3], int16_t accel[3]);
void motion_load_bias(const int16_t bias[3], const int16_t accel[3]);
void motion_forget_bias(void);

/* A factory run learns the bias anew, starting from zero. Ending one answers
 * whether it has learned a bias. */
void motion_begin_run(void);
bool motion_end_run(void);

#endif
