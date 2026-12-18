#include "motor.h"
#include "driver/delay.h"
#include "system/board.h"

void motor_init(void)
{
    trigger_motor_init();
    grip_motor_init();
}

void motor_update(uint16_t elapsed)
{
}

void stop_effects(void)
{
    silence_grips();
    board_wake();
    delay_ms(20);
}
