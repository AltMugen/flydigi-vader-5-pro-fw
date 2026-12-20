#ifndef MAIN_LIGHTING_DECODE_H
#define MAIN_LIGHTING_DECODE_H

#include "lighting/animation.h"
#include <stdbool.h>
#include <stdint.h>

/* Turns a lighting record, bare or wrapped as flash stores it, into the frames
 * the display board plays. Leaves the animation alone when the record is not
 * valid. */
bool decode_lighting(const uint8_t *data, uint16_t size, Animation *out);

#endif
