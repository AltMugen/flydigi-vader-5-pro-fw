#include "motor.h"
#include "driver/motors.h"
#include "driver/pins.h"

uint8_t left_level, right_level;
uint32_t left_phase, right_phase;
uint8_t grip_modes[2];

void set_grip_mode(uint8_t side, uint8_t mode)
{
    if (side < 2)
        grip_modes[side] = mode;
}

void grip_motor_init(void)
{
    left_level = 0;
    right_level = 0;
    left_phase = 0;
    right_phase = 0;
}

void set_grip_levels(uint8_t left, uint8_t right)
{
    if (!left)
        left_phase = 0;
    if (!right)
        right_phase = 0;
    left_level = left;
    right_level = right;
    if (pin_status() != 1)
        drive_grips(left, right);
}

void silence_grips(void)
{
    right_level = 0;
    left_level = 0;
    right_phase = 0;
    left_phase = 0;
    if (pin_status() == 1) {
        stop_grips();
        clear_grips();
    } else {
        drive_grips(0, 0);
    }
}
