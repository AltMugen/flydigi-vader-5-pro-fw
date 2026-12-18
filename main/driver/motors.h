#ifndef MAIN_MOTORS_H
#define MAIN_MOTORS_H

#include <stdint.h>

typedef struct {
    uint32_t produced, consumed, underruns;
} MotorCounters;

typedef struct {
    MotorCounters triggers, grips;
} MotorStats;

void drive_grips(uint8_t left, uint8_t right);
void drive_trigger(uint8_t channel, uint16_t duty);
void trigger_sample(uint8_t left, uint8_t right);
void grip_sample(uint8_t left, uint8_t right);
void clear_grips(void);
uint8_t motors_busy(void);
void stop_motors(void);
void stop_triggers(void);
void stop_grips(void);
void motor1_half(void);
void motor1_full(void);
void motor2_half(void);
void motor2_full(void);
void motor_stats(MotorStats *stats);

#endif
