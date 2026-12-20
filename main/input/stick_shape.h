#ifndef MAIN_STICK_SHAPE_H
#define MAIN_STICK_SHAPE_H

#include "base/side.h"
#include <stdbool.h>
#include <stdint.h>

/* Corrects one stick in place. */
void correct_radius(Side stick, int16_t *x, int16_t *y);

/* Corrects both sticks: axes holds LX, LY, RX, RY. */
void correct_sticks(int16_t *axes);

/* Corrects only the sticks whose flag is set. */
void stick_apply_radius(bool left, bool right, int16_t *axes);

#endif
