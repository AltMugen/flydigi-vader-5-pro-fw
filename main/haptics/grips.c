#include "motor.h"
#include "waveform.h"
#include "driver/motors.h"
#include "driver/pins.h"

uint8_t left_level, right_level;
uint32_t left_phase, right_phase;
uint8_t grip_modes[2];

uint8_t grip_level(uint8_t side, uint8_t level)
{
    const LevelPoint *curve = side == 0 ? weak_levels : strong_levels;
    if (!level)
        return curve[0].output;
    for (unsigned i = 1; i < 13; ++i) {
        if (level <= curve[i].input) {
            const LevelPoint *a = &curve[i - 1], *b = &curve[i];
            uint16_t span = b->input - a->input;
            uint16_t rise = b->output - a->output;
            uint16_t offset = level - a->input;
            return a->output + (offset * rise + span / 2) / span;
        }
    }
    return curve[12].output;
}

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
