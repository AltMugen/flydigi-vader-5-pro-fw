#include "display/dock_state.h"
#include "protocol/dock.h"
#include <string.h>

enum { DOCK_DEBOUNCE_MS = 2000 }; /* a dock that just appeared shows as idle this long */

static DockState dock;

void dock_state_init(void)
{
    memset(&dock, 0, sizeof dock);
}

const DockState *dock_state(void)
{
    return &dock;
}

/* True when the dock was there and is now reported gone; what it held is
 * forgotten. */
static bool clear_detached_dock(uint8_t active)
{
    if (!dock.active || active)
        return false;
    dock.debounce = 0;
    dock.active = 0;
    dock.connected = 0;
    dock.second = 0;
    dock.first = 0;
    return true;
}

static void take_connection(const uint8_t *data)
{
    uint8_t active = data[0], first = data[1];
    uint8_t second = data[2], connected = data[3];

    if (!dock.active && active) {
        dock.debounce = DOCK_DEBOUNCE_MS;
    } else if (clear_detached_dock(active)) {
        return;
    }
    if (active) {
        dock.active = active;
        dock.connected = connected;
        dock.second = second;
        dock.first = first;
    }
}

bool dock_state_take_event(bool *lights)
{
    DockEventType type;
    uint8_t size, data[sizeof dock.frame];

    *lights = false;
    if (!dock_active() || !next_dock_event(&type, data, sizeof data, &size))
        return false;
    if (type == DOCK_LIGHTS) {
        memcpy(dock.frame, data, size < sizeof data ? size : sizeof data);
        *lights = true;
    } else if (type == DOCK_CONNECTION && size >= 4) {
        take_connection(data);
    }
    return true;
}

bool dock_state_debounce(uint16_t elapsed)
{
    if (!dock.active || !dock.debounce || dock.connected)
        return false;
    if (elapsed >= dock.debounce)
        dock.debounce = 0;
    else
        dock.debounce -= elapsed;
    return true;
}
