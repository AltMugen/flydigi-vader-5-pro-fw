#ifndef MAIN_HAPTICS_TRIGGERS_H
#define MAIN_HAPTICS_TRIGGERS_H

#include "haptics/player.h"
#include "base/side.h"
#include <stdint.h>

/* One 1 ms step of the two trigger motors, each in the mode channels.c has
 * for it. level is the grips' rumble, which a TRIGGER_WAVE side follows, and
 * travel the triggers' position, both left and right. out takes what each
 * side was given, for the statistics: its samples, or its duty twice. */
void triggers_update(const uint8_t level[SIDES], const uint8_t travel[SIDES],
                     uint8_t out[SIDES][STEP_SAMPLES]);
/* Queues count samples of a stream packet. A side whose pointer is NULL takes
 * the center value. */
void triggers_write(const uint8_t *left, const uint8_t *right, uint32_t count);

/* The two halves of a TRIGGER_WAVE duty. Only triggers_update() and the tests
 * call them. */
uint8_t trigger_duty(uint8_t side, uint8_t left, uint8_t right, uint8_t value, uint8_t threshold);
uint8_t filter_duty(uint8_t side, uint8_t level);

#endif
