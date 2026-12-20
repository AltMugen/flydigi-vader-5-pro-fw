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
void pwm_stop(PwmChannel channel);
/* duty is out of 255; more than that counts as 255. */
void pwm_start(PwmChannel channel, uint16_t duty);

#endif
