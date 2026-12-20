#include "status.h"
#include "system/transitions.h"
#include "display/indication.h"
#include "protocol/output.h"
#include "system/sleep.h"
#include "system/mode_switch.h"
#include "protocol/signals.h"
#include "state.h"
#include "system/state_select.h"
#include "haptics/pulse.h"

static uint8_t active_state;

RunState requested_state(void)
{
    const DeviceStatus *s = device_status();
    return select_state(s->stage, s->power, s->mode, s->transport);
}

void check_link(void)
{
    static uint8_t last_link = 0xff;
    static uint8_t last_transport = 0xff;
    const DeviceStatus *s = device_status();
    uint8_t link = s->link;
    uint8_t previous = last_link;
    uint8_t transport = last_transport;
    if (previous == link) {
        last_transport = s->transport;
        return;
    }
    last_link = link;
    link_changed(s->mode, transport, previous, link);
    last_transport = s->transport;
    if (previous == LINK_CONNECTED && link != LINK_CONNECTED && link != LINK_UNSYNCED) {
        silence_outputs();
    }
    if (previous != LINK_CONNECTED && link == LINK_CONNECTED) {
        play_pulse((Pulse){.type = PULSE_LONG});
        if (s->mode == CONNECTION_DONGLE || s->mode == CONNECTION_BLUETOOTH)
            signal_connected();
    }
    reset_inactivity();
}

RunState current_state(void)
{
    return active_state;
}

void set_state(RunState state)
{
    active_state = state;
}

RunState update_state(void)
{
    if (active_state == STATE_BOOT || transition_busy())
        return active_state;
    RunState next = requested_state();
    RunState previous = active_state;
    if (previous == next)
        return next;
    if ((can_resume(previous, next) && resume_pending()) || transition(previous, next)) {
        active_state = next;
        return next;
    }
    return active_state;
}
