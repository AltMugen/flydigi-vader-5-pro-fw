#ifndef MAIN_TRANSITIONS_H
#define MAIN_TRANSITIONS_H

#include "control/state.h"
#include <stdbool.h>

/* Takes the controller from one state to another: routes the link, selects
 * what the display board puts out and silences the motors. False when the
 * new state refuses, and then the caller stays in the old one. */
bool transition(RunState from, RunState to);

/* Stops the rumble the host asked for and asks for the end of the pulse that
 * is playing. */
void silence_outputs(void);

#endif
