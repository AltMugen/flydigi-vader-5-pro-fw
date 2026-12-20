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
            case 0:
                if (!pulse_locked())
                    start_pulse(pulse.on_ms, pulse.off_ms, pulse.left, pulse.right, pulse.repeat);
                break;
            case 1:
                cancel_pulse();
                break;
            case 2:
                start_long_pulse();
                break;
            case 3:
                start_short_pulse();
                break;
            default:
                break;
        }
    }
}
