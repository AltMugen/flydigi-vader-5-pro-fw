#ifndef MAIN_MAGNET_COMPENSATION_H
#define MAIN_MAGNET_COMPENSATION_H

#include <stdint.h>

/* Take away what the magnet of a trigger adds to the stick on its side.
 * travel is the trigger's pull from 0 to 255, and x and y are the stick's
 * axes, corrected in place. */
void compensate_left(uint8_t travel, int16_t *x, int16_t *y);
void compensate_right(uint8_t travel, int16_t *x, int16_t *y);

/* Both sticks at once: axes holds LX, LY, RX, RY. */
void compensate_sticks(uint8_t left, uint8_t right, int16_t *axes);

#endif
