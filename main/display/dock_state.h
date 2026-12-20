#ifndef MAIN_DOCK_STATE_H
#define MAIN_DOCK_STATE_H

#include <stdbool.h>
#include <stdint.h>

/* What the dock last reported: whether it is there, what sits in it, and
 * the colours it asked for. The four flags are the bytes of the dock's
 * connection event as they came. */
typedef struct {
    uint8_t active, connected, second, first;
    uint16_t debounce; /* ms left of the time a dock that just appeared shows as idle */
    uint8_t frame[36]; /* twelve colours, of which the controller shows the last ten */
} DockState;

/* Forgets the dock. */
void dock_state_init(void);
const DockState *dock_state(void);
/* Takes one waiting event of the dock into the state; false when there was
 * none. *lights says that the event brought colours. */
bool dock_state_take_event(bool *lights);
/* Counts elapsed ms off the debounce time. True while a dock that just
 * appeared, with nothing connected, is still to be shown as idle. */
bool dock_state_debounce(uint16_t elapsed);

#endif
