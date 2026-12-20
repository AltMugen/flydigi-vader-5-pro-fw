#include "input/motion.h"
#include "base/sampling.h"

bool imu_init(void)
{
    return board_imu_init();
}

void imu_sample(Inputs *inputs)
{
    int16_t accel[3], gyro[3];
    board_imu_sample(accel, gyro);
    inputs->gyro[0] = (int16_t)(-gyro[2]);
    inputs->gyro[1] = gyro[0];
    inputs->gyro[2] = gyro[1];
    inputs->accel[0] = accel[0];
    inputs->accel[1] = accel[1];
    inputs->accel[2] = accel[2];
    inputs->imu_valid = 1;
}
