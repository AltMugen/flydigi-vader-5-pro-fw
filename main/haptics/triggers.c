#include "motor.h"
#include "driver/motors.h"
#include <stddef.h>

void drive_triggers(uint8_t lt_on, uint8_t rt_on, uint8_t left, uint8_t right,
                    uint8_t lt, uint8_t rt, uint8_t lt_threshold, uint8_t rt_threshold,
                    uint8_t *lt_out, uint8_t *rt_out)
{
    if (lt_on) {
        uint8_t level = trigger_duty(0, left, right, lt, lt_threshold);
        level = filter_duty(0, level);
        drive_trigger(0, level);
        lt_out[0] = lt_out[1] = level;
    }
    if (rt_on) {
        uint8_t level = trigger_duty(1, left, right, rt, rt_threshold);
        level = filter_duty(1, level);
        drive_trigger(1, level);
        rt_out[0] = rt_out[1] = level;
    }
}

void trigger_motor_init(void)
{
}

void load_trigger_program(uint8_t side, const TriggerProgram *program)
{
    load_effect(side, program);
}

void trigger_reset(uint8_t side)
{
    reset_effect(side);
}

void write_trigger_samples(const uint8_t *left, const uint8_t *right, uint32_t count)
{
    if ((!left && !right) || !count)
        return;
    for (uint32_t i = 0; i < count; ++i)
        trigger_sample(left ? left[i] : 128, right ? right[i] : 128);
}
