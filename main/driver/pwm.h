#ifndef MAIN_PWM_H
#define MAIN_PWM_H

#include <stdint.h>

enum { PWM_BUFFER_LENGTH = 160 };

typedef struct {
    uint16_t right[PWM_BUFFER_LENGTH];
    uint16_t left[PWM_BUFFER_LENGTH];
} PwmBuffers;

extern PwmBuffers pwm_buffers;

void pwm_tim1_init(uint32_t frequency);
void pwm_tim4_init(uint32_t frequency);
void pwm_stop(uint8_t channel);
void pwm_start(uint8_t channel, uint16_t frequency, uint16_t duty);

/* Zero duty stops a trigger channel. Grips keep running at zero. */
static inline void trigger_pwm(uint8_t channel, uint16_t duty)
{
    if (duty == 0)
        pwm_stop(channel);
    else
        pwm_start(channel, 0, duty);
}

#endif
