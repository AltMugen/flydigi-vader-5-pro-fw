/* The board's sampling functions that input calls, reading nothing. */
#include "base/sampling.h"
#include <string.h>

void read_axes(RawAxes *axes)
{
    memset(axes, 0, sizeof *axes);
}

uint16_t read_battery(void)
{
    return 0;
}

void read_buttons(ButtonPins *pins)
{
    memset(pins, 0, sizeof *pins);
}

SwitchPosition read_mode_switch(void)
{
    return SWITCH_UNREAD;
}

bool board_imu_init(void)
{
    return true;
}

bool board_imu_sample(int16_t accel[3], int16_t gyro[3])
{
    memset(accel, 0, 3 * sizeof *accel);
    memset(gyro, 0, 3 * sizeof *gyro);
    return true;
}
