#ifndef MAIN_PWM_H
#define MAIN_PWM_H

#include <stdint.h>

/* The four motor outputs. pwm_stop() and pwm_start() take one of these as
 * their channel. */
typedef enum {
    PWM_TRIGGER_LEFT,
    PWM_TRIGGER_RIGHT,
    PWM_GRIP_LEFT,
    PWM_GRIP_RIGHT,
    PWM_CHANNELS
} PwmChannel;

void pwm_tim1_init(uint32_t frequency);
void pwm_tim4_init(uint32_t frequency);
void pwm_stop(uint8_t channel);
void pwm_start(uint8_t channel, uint16_t duty);

/* Zero duty stops a trigger channel. Grips keep running at zero. */
static inline void trigger_pwm(uint8_t channel, uint16_t duty)
{
    if (duty == 0)
        pwm_stop(channel);
    else
        pwm_start(channel, duty);
}

#endif
