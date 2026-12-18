#include "motors.h"
#include "pwm.h"
#include <stdbool.h>

static volatile uint32_t trigger_produced, trigger_consumed;
static volatile uint32_t grip_produced, grip_consumed;

static inline void trigger_pwm(uint8_t channel, uint16_t duty)
{
    if (duty == 0)
        pwm_stop(channel);
    else
        pwm_start(channel, 0, duty);
}

void drive_trigger(uint8_t channel, uint16_t duty)
{
    if (channel == 0)
        trigger_pwm(0, duty);
    else if (channel == 1)
        trigger_pwm(1, duty);
}

static bool clipped(uint16_t magnitude)
{
    if (magnitude > UINT8_MAX)
        return true;
    return false;
}

static inline uint16_t amplitude(uint8_t sample)
{
    int16_t centered = sample - 128;
    int16_t magnitude;
    if (centered < 0) {
        magnitude = -centered;
    } else {
        magnitude = centered;
    }
    magnitude *= 2;
    return clipped(magnitude) ? UINT8_MAX : magnitude;
}

void trigger_sample(uint8_t left, uint8_t right)
{
    uint16_t l = amplitude(left);
    uint16_t r = amplitude(right);
    drive_trigger(0, l);
    drive_trigger(1, r);
    ++trigger_produced;
    ++trigger_consumed;
}

void grip_sample(uint8_t left, uint8_t right)
{
    uint16_t l = amplitude(left);
    uint16_t r = amplitude(right);
    drive_grips(l, r);
    ++grip_produced;
    ++grip_consumed;
}

void clear_grips(void)
{
    drive_grips(0, 0);
}

uint8_t motors_busy(void)
{
    return 0;
}

void stop_motors(void)
{
    pwm_stop(0);
    pwm_stop(1);
    drive_grips(0, 0);
}

void stop_triggers(void)
{
    pwm_stop(0);
    pwm_stop(1);
}

void stop_grips(void)
{
    drive_grips(0, 0);
}

void motor1_half(void)
{
}

void motor1_full(void)
{
}

void motor2_half(void)
{
}

void motor2_full(void)
{
}

void motor_stats(MotorStats *stats)
{
    if (!stats)
        return;

    stats->triggers.produced = trigger_produced;
    stats->triggers.consumed = trigger_consumed;
    stats->triggers.underruns = 0;
    stats->grips.produced = grip_produced;
    stats->grips.consumed = grip_consumed;
    stats->grips.underruns = 0;
    trigger_produced = 0;
    trigger_consumed = 0;
    grip_produced = 0;
    grip_consumed = 0;
}
