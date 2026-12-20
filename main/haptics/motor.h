#ifndef MAIN_HAPTICS_MOTOR_H
#define MAIN_HAPTICS_MOTOR_H

#include "haptics/player.h"
#include "haptics/triggers.h"
#include <stdint.h>

void set_grip_mode(uint8_t side, uint8_t mode);
void grip_motor_init(void);
void update_grips(uint8_t left, uint8_t right, uint8_t feedback, uint8_t locked, uint8_t *left_out,
                  uint8_t *right_out);
void set_grip_levels(uint8_t left, uint8_t right);
void silence_grips(void);

#endif
