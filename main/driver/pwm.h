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

/* Starts the timers with every motor at rest. */
void pwm_init(void);
void pwm_stop(PwmChannel channel);
/* duty is out of 255; more than that counts as 255. */
void pwm_start(PwmChannel channel, uint16_t duty);
void pwm_stop_grips(void);

#endif
