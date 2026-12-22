#include "control/link_watch.h"
#include "haptics/notify.h"
#include "protocol/signals.h"
#include "control/sleep.h"
#include "control/transitions.h"
#include "system/modes.h"
#include "system/status.h"
#include <stdint.h>

enum { NOT_SEEN = 0xff };

/* The link and the transport as the last pass found them, a LinkStatus and a
 * Transport, or NOT_SEEN before the first pass. Only link_watch_update()
 * writes them. */
static struct {
    uint8_t link, transport;
} seen = {NOT_SEEN, NOT_SEEN};

void link_watch_update(void)
{
    const DeviceStatus *s = device_status();
    LinkStatus link = s->link;
    uint8_t previous = seen.link;
    uint8_t transport = seen.transport;
    if (previous == link) {
        seen.transport = s->transport;
        return;
    }
    seen.link = link;
    link_changed(s->mode, transport, previous, link);
    seen.transport = s->transport;
    /* A lost link silences the outputs when it goes to LINK_SEARCHING or
     * LINK_LAST, not when it goes to LINK_UNPAIRED, which the radio chip
     * reports when it has no paired receiver and is pairing (see
     * system/modes.h). The factory image does the same. The rumble that
     * came through the radio chip then ends by itself: rumble_update() drops a
     * level that is not repeated for HOLD_TICKS passes. A trigger mode that
     * the host has set stays. */
    if (previous == LINK_CONNECTED && link != LINK_CONNECTED && link != LINK_UNPAIRED) {
        silence_outputs();
    }
    if (previous != LINK_CONNECTED && link == LINK_CONNECTED) {
        request_pulse((Pulse){.type = PULSE_LONG});
        if (s->mode == CONNECTION_DONGLE || s->mode == CONNECTION_BLUETOOTH)
            signal_connected();
    }
    reset_inactivity();
}
