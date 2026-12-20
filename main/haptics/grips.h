#ifndef MAIN_HAPTICS_GRIPS_H
#define MAIN_HAPTICS_GRIPS_H

#include "haptics/player.h" /* STEP_SAMPLES */
#include "base/side.h"
#include <stdbool.h>
#include <stdint.h>

/* The two grip motors. Each takes a level: the host's rumble, or a level of
 * the controller's own that plays instead while it is not 0. */

/* No level of the controller's own is set. The motors are not touched. */
void grip_motor_init(void);
/* Whether a side plays the host's rumble: its channel is in GRIP_WAVE. */
void grips_enable_rumble(Side side, bool enabled);
/* Sets the controller's own levels and drives the motors with them. A side at
 * 0 goes back to the host's rumble on the next step. */
void grips_set_levels(uint8_t left, uint8_t right);
/* grips_set_levels(0, 0). */
void silence_grips(void);
/* One 1 ms step. rumble is what the host asks of the left and the right grip.
 * It reaches a motor when feedback is on and no pulse has locked the grips.
 * out takes the level each side was asked for, STEP_SAMPLES times, for the
 * statistics, and the center value for a side that plays nothing. */
void grips_update(const uint8_t rumble[SIDES], bool feedback, bool locked,
                  uint8_t out[SIDES][STEP_SAMPLES]);

#endif
