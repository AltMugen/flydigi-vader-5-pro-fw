#ifndef MAIN_IMU_H
#define MAIN_IMU_H

#include <stdint.h>

uint8_t imu_identify(void);
uint8_t imu_power_down(void);
uint8_t imu_configure(void);
void imu_read(int16_t accel[3], int16_t gyro[3]);

#endif
