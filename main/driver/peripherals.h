#ifndef MAIN_PERIPHERALS_H
#define MAIN_PERIPHERALS_H

/* The motors' PWM timers. board_imu_init() and board_imu_sample(), which
 * peripherals.c also defines, are declared in base/sampling.h. */

void board_pwm_init(void);

#endif
