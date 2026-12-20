#ifndef MAIN_MOTOR_TEST_H
#define MAIN_MOTOR_TEST_H

#include <stdbool.h>
#include <stdint.h>

/* Runs the motors for the factory test: at four steady strengths, or one
 * motor through a sweep of five seconds. */

/* The factory image's numbers. The firmware sends only the first two. */
typedef enum {
    MOTOR_TEST_BEGIN = 0, /* puts every channel in its stream mode */
    MOTOR_TEST_END = 1,
    MOTOR_TEST_STOP_SWEEP = 2, /* the test goes on */
    /* Start a sweep of one motor. */
    MOTOR_TEST_LT = 16,
    MOTOR_TEST_RT,
    MOTOR_TEST_LEFT,
    MOTOR_TEST_RIGHT
} MotorTestOp;

typedef enum {
    MOTOR_TEST_OK = 0,
    MOTOR_TEST_NOT_RUNNING = 1, /* the operation needs a MOTOR_TEST_BEGIN first */
    MOTOR_TEST_UNKNOWN = 255
} MotorTestStatus;

void motor_test_init(void);
/* value is the peak strength of a sweep, out of 255. Nothing else reads it. */
MotorTestStatus motor_test_command(MotorTestOp op, uint8_t value);
/* True between MOTOR_TEST_BEGIN and MOTOR_TEST_END. */
bool motor_test_active(void);
/* Runs the motors at these strengths, out of 255, until 150 ms pass without
 * another call. Ignored while the test is not running. */
void motor_test_drive(uint8_t left, uint8_t right, uint8_t lt, uint8_t rt);
/* Once per pass, with the milliseconds since the last one. */
void motor_test_update(uint16_t elapsed);

#endif
