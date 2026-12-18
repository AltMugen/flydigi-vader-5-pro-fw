#ifndef MAIN_PWM_H
#define MAIN_PWM_H

#include <stdint.h>

void pwm_tim1_init(uint32_t frequency);
void pwm_tim4_init(uint32_t frequency);
void pwm_stop(uint8_t channel);
void pwm_start(uint8_t channel, uint16_t frequency, uint16_t duty);

#endif
