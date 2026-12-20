#include "input/motion.h"
#include "base/ram_code.h"
#include "base/sampling.h"
#include "input/calibration.h"

static MotionState motion_state;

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

void motion_init(void)
{
    gyro_reset(&motion_state.gyro);
    motion_state.gyro_saved = false;
}

bool motion_bias(int16_t bias[3], int16_t accel[3])
{
    gyro_offsets(&motion_state.gyro, bias, accel);
    return gyro_ready(&motion_state.gyro);
}

void motion_load_bias(const int16_t bias[3], const int16_t accel[3])
{
    gyro_load(&motion_state.gyro, bias, accel);
}

void motion_forget_bias(void)
{
    gyro_reset(&motion_state.gyro);
}

void motion_begin_run(void)
{
    static const int16_t zero_bias[3] = {0};
    gyro_load(&motion_state.gyro, zero_bias, zero_bias);
    gyro_begin(&motion_state.gyro);
}

bool motion_end_run(void)
{
    bool complete = gyro_complete(&motion_state.gyro);
    gyro_end(&motion_state.gyro);
    return complete;
}

RAM_CODE bool motion_update(uint16_t ms, const int16_t gyro[3], const int16_t accel[3],
                            Controls *out)
{
    gyro_process(&motion_state.gyro, gyro, accel, out->gyro, out->accel, ms);
    if (gyro_take_change(&motion_state.gyro) && !motion_state.gyro_saved) {
        motion_state.gyro_saved = true;
        save_learned_bias();
    }

    GyroRecord record = {0};
    record.signature = gyro_ready(&motion_state.gyro) ? GYRO_SIGNATURE : 0;
    record.revision = gyro_adjustments(&motion_state.gyro);
    gyro_offsets(&motion_state.gyro, record.bias, record.accel);
    publish_gyro(&record);
    return gyro_ready(&motion_state.gyro);
}
