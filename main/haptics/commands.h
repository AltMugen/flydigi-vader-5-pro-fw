#ifndef MAIN_HAPTIC_COMMANDS_H
#define MAIN_HAPTIC_COMMANDS_H

#include <stdbool.h>
#include <stdint.h>

int motor_control(const uint8_t *data, uint8_t size);
void timed_motor(const uint8_t *data);
bool motor_playing(void);

#endif
