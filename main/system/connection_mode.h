#ifndef MAIN_CONNECTION_MODE_H
#define MAIN_CONNECTION_MODE_H

#include "base/frame.h"
#include "system/modes.h"
#include <stdint.h>

/* Works out which ConnectionMode a request, a stored record or the switch on
 * the back stands for. Reads nothing but its arguments. */

typedef enum { MODE_INVALID, MODE_SAME, MODE_CHANGED } ModeChangeStatus;

/* What a request comes to. `mode` is what was asked for, CONNECTION_NONE when
 * the request is MODE_INVALID. */
typedef struct {
    ConnectionMode mode;
    ModeChangeStatus status;
} ModeChange;

/* The two take the mode as the byte that flash or a request holds. This is
 * where it is checked. normalize_mode() turns the two aliases into the modes
 * they stand for, and a value that names no mode into CONNECTION_DONGLE. */
ConnectionMode normalize_mode(uint8_t mode);
ModeChange resolve_mode(ConnectionMode current, uint8_t requested);
/* The mode for a position of the switch. The Bluetooth position keeps
 * Flashplay when it is already selected; SWITCH_UNREAD, or a value that is no
 * position, keeps `current`. */
ConnectionMode mode_for_switch(SwitchPosition position, ConnectionMode current);

#endif
