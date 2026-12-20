#ifndef MAIN_REPORTS_H
#define MAIN_REPORTS_H

#include "input/inputs.h"
#include <stdbool.h>
#include <stdint.h>

typedef union {
    struct {
        unsigned up : 1, down : 1, left : 1, right : 1;
        unsigned start : 1, back : 1, ls : 1, rs : 1;
        unsigned lb : 1, rb : 1, guide : 1, reserved : 1;
        unsigned a : 1, b : 1, x : 1, y : 1;
    };
    struct {
        uint16_t bits, extra;
    };
} XButtons;

void convert_xinput(const Inputs *inputs, XButtons *out, uint16_t sticks[4], uint16_t triggers[4]);
/* Each fills frame with the report for inputs; false means there is none to
 * send. */
bool build_xinput(uint8_t *frame, const Inputs *inputs);
bool build_dinput(uint8_t *frame, const Inputs *inputs);

#endif
