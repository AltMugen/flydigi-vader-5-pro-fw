#include "base/sampling.h"
#include "driver/imu.h"

int board_imu_init(void)
{
    return imu_configure() == 0;
}

int board_imu_sample(int16_t accel[3], int16_t gyro[3])
{
    if (!accel || !gyro)
        return 2;
    imu_read(accel, gyro);
    return 0;
}
