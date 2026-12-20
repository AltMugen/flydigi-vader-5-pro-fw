#ifndef MAIN_MOTOR_TEST_H
#define MAIN_MOTOR_TEST_H

#include <stdbool.h>
#include <stdint.h>

void set_test_motors(uint8_t left, uint8_t right, uint8_t lt, uint8_t rt);
bool motor_test_active(void);
void motor_test_init(void);
void motor_test_update(uint16_t elapsed);
void motor_test_command(uint8_t op, uint8_t value, uint8_t *status);

#endif
