#include "protocol/signals.h"
#include "state.h"
#include "haptics/pulse.h"

void link_changed(uint8_t mode, uint8_t transport, uint8_t old_link, uint8_t new_link);
void reset_inactivity(void);
void clear_output(void);
int transition_busy(void);
int resume_pending(void);

static uint8_t active_state;

RunState requested_state(void)
{
    const DeviceStatus *s = device_status();
    return select_state(s->startup, s->power, s->mode, s->transport);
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
    if (previous == 1 && link != 1 && link != 2) {
        clear_output();
        play_pulse((Pulse){.type = 1});
    }
    if (previous != 1 && link == 1) {
        play_pulse((Pulse){.type = 2});
        if (s->mode == 1 || s->mode == 2)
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
