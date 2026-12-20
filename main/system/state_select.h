#ifndef MAIN_STATE_SELECT_H
#define MAIN_STATE_SELECT_H

#include "system/state.h"
#include <stdbool.h>
#include <stdint.h>

/* Which state the scheduler should be in, from the four bytes of
 * DeviceStatus that decide it. They are taken as bytes because this is where
 * they are checked: a value outside its enumeration selects STATE_BOOT. */
RunState select_state(uint8_t stage, uint8_t power, uint8_t mode, uint8_t transport);

/* Whether a change of state may be a resume, which skips the transition:
 * out of sleep into a running state, or from one running state to another. */
bool can_resume(RunState from, RunState to);

#endif
