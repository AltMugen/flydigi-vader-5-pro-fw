#ifndef MAIN_IMU_H
#define MAIN_IMU_H

#include <stdbool.h>
#include <stdint.h>

/* True when the sensor answers with the expected identity. */
bool imu_identify(void);
/* True when the sensor reads back as powered down. */
bool imu_power_down(void);
/* Sets the sensor up for sampling. False when it is not the expected sensor
 * or does not power down first. */
bool imu_configure(void);
void imu_read(int16_t accel[3], int16_t gyro[3]);

#endif
