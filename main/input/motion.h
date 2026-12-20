#ifndef MAIN_INPUT_MOTION_H
#define MAIN_INPUT_MOTION_H

#include "base/frame.h"
#include <stdbool.h>

bool imu_init(void);
/* Reads the motion sensor and turns its axes to the controller's. */
void imu_sample(Inputs *inputs);

#endif
