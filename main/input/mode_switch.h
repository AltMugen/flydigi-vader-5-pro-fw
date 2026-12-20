#ifndef MAIN_INPUT_MODE_SWITCH_H
#define MAIN_INPUT_MODE_SWITCH_H

#include "base/frame.h"
#include <stdbool.h>
#include <stdint.h>

void switch_debounce_init(void);
/* True when the mode switch has settled in a new position. */
bool debounce_switch(SwitchPosition position);
/* The settled SwitchPosition, UINT8_MAX until the first one. */
uint8_t stable_mode(void);
/* How many times the settled position has moved since switch_debounce_init(). */
uint8_t mode_changes(void);

#endif
