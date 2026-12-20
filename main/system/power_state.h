#ifndef MAIN_POWER_STATE_H
#define MAIN_POWER_STATE_H

#include "system/modes.h"
#include "input/inputs.h"

/* Whether the controller is on or in standby, and the once-a-pass work that
 * decides it: the deferred requests, the change of connection mode, the
 * sleep button, the idle and battery countdowns. */

void power_init(void);
/* What the rest of the firmware is told. */
PowerState power_state(void);
void power_update(const Inputs *inputs);
/* What is left of power_update() while the scheduler runs nothing else. */
void power_idle(void);
/* Makes the next power_update() act on the power state again, as if it had
 * just changed. */
void power_normal(void);
/* Silences the grip motors and gives the display board time to wake. */
void stop_effects(void);

#endif
