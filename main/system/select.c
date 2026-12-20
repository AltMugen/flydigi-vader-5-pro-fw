#include "status.h"
#include "scheduler.h"
#include "state.h"
#include <stdbool.h>

static bool paired_mode(uint8_t mode)
{
    return on_bluetooth(mode);
}

RunState select_state(uint8_t stage, uint8_t power, uint8_t mode, uint8_t transport)
{
    if (stage > STAGE_FACTORY || power > DEVICE_RESUMING || mode < CONNECTION_DONGLE ||
        mode > CONNECTION_LAST || transport > TRANSPORT_INJECTED)
        return STATE_BOOT;

    if (power == DEVICE_STANDBY) {
        if (stage == STAGE_FACTORY)
            return STATE_FACTORY;
        return stage == STAGE_SEQUENCE ? STATE_SEQUENCE : STATE_SLEEP;
    }
    if (transport == TRANSPORT_INJECTED)
        return STATE_BOOT;
    if (stage == STAGE_FACTORY)
        return STATE_FACTORY;
    if (stage == STAGE_SEQUENCE)
        return STATE_SEQUENCE;
    if (power == DEVICE_RESUMING)
        return STATE_READY;
    if (mode == CONNECTION_FLASHPLAY)
        return STATE_RAW;
    if (mode == CONNECTION_SWITCH)
        return STATE_COMPANION;
    if (!paired_mode(mode))
        return transport == TRANSPORT_WIRELESS ? STATE_RUN_WIRELESS : STATE_RUN;
    return transport == TRANSPORT_CABLE ? STATE_RUN : STATE_COMPANION;
}

int can_resume(RunState from, RunState to)
{
    if (from == STATE_SLEEP) {
        return (to >= STATE_RUN && to <= STATE_RAW);
    }
    if (!(from >= STATE_RUN && from <= STATE_RAW) || !(to >= STATE_RUN && to <= STATE_RAW))
        return 0;
    return from != to;
}
