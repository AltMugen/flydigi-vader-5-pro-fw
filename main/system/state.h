#ifndef MAIN_STATE_H
#define MAIN_STATE_H

#include "status.h"

typedef enum {
    STATE_NONE,
    STATE_BOOT,
    STATE_FACTORY,
    STATE_SEQUENCE,
    STATE_SLEEP,
    STATE_READY,
    STATE_RUN,
    /* A dongle mode off the cable. It runs as STATE_RUN does and is a state of
     * its own so that plugging or pulling the cable is a change of state,
     * which sets the link up again or resumes it, see can_resume(). */
    STATE_RUN_WIRELESS,
    STATE_COMPANION,
    STATE_RAW,
    STATE_COUNT
} RunState;

RunState requested_state(void);
RunState current_state(void);
void set_state(RunState state);
RunState update_state(void);
void check_link(void);

int transition(RunState from, RunState to);
RunState select_state(uint8_t stage, uint8_t power, uint8_t mode, uint8_t transport);
int can_resume(RunState from, RunState to);

#endif
