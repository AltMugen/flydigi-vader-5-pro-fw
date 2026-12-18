#ifndef MAIN_STORAGE_STATE_H
#define MAIN_STORAGE_STATE_H

#include "system/device.h"
#include "system/settings.h"
#include "system/status.h"
#include "haptics/profile.h"
#include "input/calibration.h"

extern LinkState link;
extern Settings config;
extern DeviceInfo device;
extern HapticProfile haptics;
extern StickRecord sticks;
extern GyroRecord gyro, live_gyro;
extern ModelChange model_request;

void load_calibration(void);

#endif
