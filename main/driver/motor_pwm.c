#include "motors.h"
#include "pwm.h"

void drive_grips(uint8_t left, uint8_t right)
{
    pwm_start(2, 0, left);
    pwm_start(3, 0, right);
}

void drive_trigger(uint8_t channel, uint16_t duty)
{
    if (channel == 0)
        trigger_pwm(0, duty);
    else if (channel == 1)
        trigger_pwm(1, duty);
}
