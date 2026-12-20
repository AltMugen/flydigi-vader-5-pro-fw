#ifndef MAIN_MOTORS_H
#define MAIN_MOTORS_H

#include "base/side.h"
#include <stdbool.h>
#include <stdint.h>

/* The motor outputs. The haptics code drives them; the board's PWM and
 * sample timers provide them, and a build of haptics on its own supplies
 * stand-ins. */

typedef struct {
    uint32_t produced, consumed, underruns;
} MotorCounters;

typedef struct {
    MotorCounters triggers, grips;
} MotorStats;

void drive_grips(uint8_t left, uint8_t right);
/* Anything but LEFT and RIGHT is ignored. */
void drive_trigger(Side side, uint16_t duty);
void trigger_sample(uint8_t left, uint8_t right);
bool motors_busy(void);
void stop_motors(void);
void stop_triggers(void);
void motor_stats(MotorStats *stats);

#endif
