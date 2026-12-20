#ifndef MAIN_CONNECTION_MODE_H
#define MAIN_CONNECTION_MODE_H

#include "base/frame.h"
#include <stdint.h>

/* Works out which ConnectionMode a request, a stored record or the switch on
 * the back stands for. Reads nothing but its arguments. */

/* What a request comes to. `mode` is the ConnectionMode asked for, 0 when the
 * request is MODE_INVALID. */
typedef struct {
    uint8_t mode;
    uint8_t status; /* MODE_INVALID, MODE_SAME or MODE_CHANGED */
} ModeChange;

enum { MODE_INVALID, MODE_SAME, MODE_CHANGED };

/* Turns the two aliases into the modes they stand for, and a value that names
 * no mode into CONNECTION_DONGLE. */
uint8_t normalize_mode(uint8_t mode);
ModeChange resolve_mode(uint8_t current, uint8_t requested);
/* The mode for a position of the switch. The Bluetooth position keeps
 * Flashplay when it is already selected; SWITCH_UNREAD, or a value that is no
 * position, keeps `current`. */
uint8_t mode_for_switch(SwitchPosition position, uint8_t current);

#endif
