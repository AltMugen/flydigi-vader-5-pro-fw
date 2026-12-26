#ifndef MAIN_HAPTICS_TRIGGERS_H
#define MAIN_HAPTICS_TRIGGERS_H

#include "haptics/player.h"
#include "base/side.h"
#include <stdint.h>

/* One 1 ms step of the two trigger motors, each in the mode channels.c has
 * for it. level is what a TRIGGER_WAVE side follows, left and right: the
 * grips' rumble, or with direct the triggers' own levels, which play whether
 * or not the trigger is pressed. travel is the triggers' position. out takes
 * what each side was given, for the statistics: its samples, or its duty
 * twice. */
void triggers_update(const uint8_t level[SIDES], const uint8_t travel[SIDES], bool direct,
                     uint8_t out[SIDES][STEP_SAMPLES]);
/* Queues count samples of a stream packet. A side whose pointer is NULL takes
 * the center value. */
void triggers_silence(void);
void triggers_write(const uint8_t *left, const uint8_t *right, uint32_t count);

#endif
