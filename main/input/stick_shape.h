#ifndef MAIN_STICK_SHAPE_H
#define MAIN_STICK_SHAPE_H

#include <stdint.h>

/* Corrects one stick in place. stick is 0 for the left stick and 1 for the
 * right one. */
void correct_radius(uint8_t stick, int16_t *x, int16_t *y);

/* Corrects both sticks: axes holds LX, LY, RX, RY. */
void correct_sticks(int16_t *axes);

/* Corrects only the sticks whose flag is set. */
void stick_apply_radius(uint8_t left, uint8_t right, int16_t *axes);

#endif
