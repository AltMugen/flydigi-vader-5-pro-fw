#ifndef MAIN_FACTORY_H
#define MAIN_FACTORY_H

#include "base/frame.h"
#include <stdint.h>

enum {
    FACTORY_ENTER,
    FACTORY_EXIT,
    FACTORY_CALIBRATE,
    FACTORY_LED,
    FACTORY_RAW_AXES,
    FACTORY_RESET,
    FACTORY_MODEL,
    FACTORY_MOTORS
};

void queue_test(uint8_t command, uint8_t value);
void queue_motor_test(uint8_t left, uint8_t right, uint8_t l_trigger, uint8_t r_trigger);
uint8_t read_test_mouse(uint8_t *active, int16_t *x, int16_t *y);
uint8_t test_mouse_active(void);
void reset_test_mouse(void);
void test_init(void);
void test_begin(void);
void test_end(void);

void test_update(uint16_t elapsed, Inputs *inputs);

#endif
