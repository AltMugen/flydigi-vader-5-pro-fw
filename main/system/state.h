#ifndef MAIN_STATE_H
#define MAIN_STATE_H

#include "system/modes.h"

/* The state of system/modes.h that the scheduler is in, and its changes. */

/* The state the device status asks for now. */
RunState requested_state(void);
RunState current_state(void);
/* For boot.c, which enters the first state itself. */
void set_state(RunState state);
/* Moves to the requested state unless the controller is still booting, the
 * indication is busy with a change, or the transition is refused. Returns the
 * state after that. */
RunState update_state(void);

#endif
