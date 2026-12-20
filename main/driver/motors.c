#include "base/motors.h"
#include "driver/pwm.h"
#include <stdbool.h>

/* Trigger samples played since motor_stats() last read and cleared the
 * counts. trigger_sample() plays each sample as it arrives, so the two
 * always agree. */
static struct {
    volatile uint32_t produced, consumed;
} counters;

static bool clipped(uint16_t magnitude)
{
    if (magnitude > UINT8_MAX)
        return true;
    return false;
}

static inline uint16_t amplitude(uint8_t sample)
{
    int16_t centered = (int16_t)(sample - 128);
    int16_t magnitude;
    if (centered < 0) {
        magnitude = (int16_t)(-centered);
    } else {
        magnitude = centered;
    }
    magnitude *= 2;
    return clipped(magnitude) ? UINT8_MAX : magnitude;
}

/* Zero duty stops a trigger channel. Grips keep running at zero. */
static inline void trigger_pwm(PwmChannel channel, uint16_t duty)
{
    if (duty == 0)
        pwm_stop(channel);
    else
        pwm_start(channel, duty);
}

void drive_grips(uint8_t left, uint8_t right)
{
    pwm_start(PWM_GRIP_LEFT, left);
    pwm_start(PWM_GRIP_RIGHT, right);
}

void drive_trigger(uint8_t channel, uint16_t duty)
{
    if (channel == PWM_TRIGGER_LEFT || channel == PWM_TRIGGER_RIGHT)
        trigger_pwm((PwmChannel)channel, duty);
}

void trigger_sample(uint8_t left, uint8_t right)
{
    uint16_t l = amplitude(left);
    uint16_t r = amplitude(right);
    trigger_pwm(PWM_TRIGGER_LEFT, l);
    trigger_pwm(PWM_TRIGGER_RIGHT, r);
    ++counters.produced;
    ++counters.consumed;
}

/* Kept from the factory image. Always false: no output here can be busy. */
bool motors_busy(void)
{
    return false;
}

void stop_motors(void)
{
    pwm_stop(PWM_TRIGGER_LEFT);
    pwm_stop(PWM_TRIGGER_RIGHT);
    drive_grips(0, 0);
}

void stop_triggers(void)
{
    pwm_stop(PWM_TRIGGER_LEFT);
    pwm_stop(PWM_TRIGGER_RIGHT);
}

void motor_stats(MotorStats *stats)
{
    if (!stats)
        return;

    stats->triggers.produced = counters.produced;
    stats->triggers.consumed = counters.consumed;
    stats->triggers.underruns = 0;
    stats->grips.produced = 0;
    stats->grips.consumed = 0;
    stats->grips.underruns = 0;
    counters.produced = 0;
    counters.consumed = 0;
}
