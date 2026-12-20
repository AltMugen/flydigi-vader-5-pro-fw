#include "motor.h"
#include "driver/delay.h"
#include "driver/board.h"

void motor_init(void)
{
    grip_motor_init();
}

void stop_effects(void)
{
    silence_grips();
    board_wake();
    delay_ms(20);
}
