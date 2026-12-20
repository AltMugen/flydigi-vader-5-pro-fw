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
    STATE_RUN_ALT,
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
