#include "system/connection_mode.h"
#include "system/modes.h"

uint8_t normalize_mode(uint8_t mode)
{
    if (mode < CONNECTION_DONGLE || mode > CONNECTION_LAST)
        return CONNECTION_DONGLE;
    if (mode == CONNECTION_DONGLE_ALIAS)
        return CONNECTION_DONGLE;
    if (mode == CONNECTION_BLUETOOTH_ALIAS)
        return CONNECTION_BLUETOOTH;
    return mode;
}

ModeChange resolve_mode(uint8_t current, uint8_t requested)
{
    if (requested < CONNECTION_DONGLE || requested > CONNECTION_LAST)
        return (ModeChange){0, MODE_INVALID};
    uint8_t mode = normalize_mode(requested);
    return (ModeChange){mode, mode == current ? MODE_SAME : MODE_CHANGED};
}

uint8_t mode_for_switch(SwitchPosition position, uint8_t current)
{
    switch (position) {
        case SWITCH_AT_DONGLE:
            return CONNECTION_DONGLE;
        case SWITCH_AT_BLUETOOTH:
            return current == CONNECTION_FLASHPLAY ? CONNECTION_FLASHPLAY : CONNECTION_BLUETOOTH;
        case SWITCH_AT_NS:
            return CONNECTION_SWITCH;
        default:
            return current;
    }
}
