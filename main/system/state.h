#ifndef MAIN_STATE_H
#define MAIN_STATE_H

/* What the scheduler runs in a pass. state_select.h says which state the
 * device status asks for, and transitions.h takes the controller there. */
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
