#include "motor.h"

uint8_t rumble_triggers[2], rumble_thresholds[2], rumble_grips[2];
uint32_t lt_phase, rt_phase, lg_phase, rg_phase;

void rumble_init(void)
{
    rumble_triggers[0] = rumble_triggers[1] = 0;
    rumble_thresholds[0] = rumble_thresholds[1] = 6;
    rumble_grips[0] = rumble_grips[1] = 0;
    lt_phase = 0;
    rt_phase = 0;
    lg_phase = 0;
    rg_phase = 0;
}

void configure_trigger_wave(uint8_t side, uint8_t mode, uint8_t level, uint8_t threshold)
{
    if (side > 1)
        return;
    rumble_triggers[side] = mode;
    rumble_thresholds[side] = threshold;
    if (side == 0)
        lt_phase = 0;
    else
        rt_phase = 0;
}

void configure_grip_wave(uint8_t side, uint8_t mode, uint8_t level)
{
    if (side > 1)
        return;
    rumble_grips[side] = mode;
    if (side == 0)
        lg_phase = 0;
    else
        rg_phase = 0;
}
