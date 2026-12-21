#ifndef MAIN_STATE_SELECT_H
#define MAIN_STATE_SELECT_H

#include "control/state.h"
#include "system/modes.h"
#include <stdbool.h>

/* Which state the scheduler should be in, from the four fields of
 * DeviceStatus that decide it. This is where they are checked: a value
 * outside its enumeration selects STATE_BOOT. */
RunState select_state(StartupStage stage, PowerState power, ConnectionMode mode,
                      Transport transport);

/* Whether a change of state may be a resume, which skips the transition:
 * out of sleep into a running state, or from one running state to another. */
bool can_resume(RunState from, RunState to);

#endif
