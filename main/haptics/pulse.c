#include "pulse.h"
#include "haptics/profile.h"
#include "engine.h"

static volatile Pulse request;
static volatile uint8_t pending, refresh, target;

void refresh_haptics(uint8_t group)
{
    target = group;
    refresh = 1;
}

void play_pulse(Pulse pulse)
{
    request = pulse;
    pending = 1;
}

void process_pulses(void)
{
    if (refresh) {
        uint8_t group = target;
        refresh = 0;
        reload_effects(group);
    }
    if (pending) {
        Pulse pulse = request;
        pending = 0;
        switch (pulse.type) {
            case PULSE_CUSTOM:
                if (!pulse_locked())
                    start_pulse(pulse.on_ms, pulse.off_ms, pulse.left, pulse.right, pulse.repeat);
                break;
            case PULSE_CANCEL:
                cancel_pulse();
                break;
            case PULSE_LONG:
                start_long_pulse();
                break;
            case PULSE_SHORT:
                start_short_pulse();
                break;
            default:
                break;
        }
    }
}
