#ifndef MAIN_INPUTS_H
#define MAIN_INPUTS_H

#include "base/frame.h"
#include "base/sampling.h"
#include "input/mode_switch.h"
#include "input/overrides.h"
#include "input/process.h"
#include "input/sample.h"

int imu_init(void);
void imu_sample(Inputs *inputs);

#endif
