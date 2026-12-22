#include "control/state_select.h"
#include "base/ram_code.h"

RAM_CODE RunState select_state(StartupStage stage, PowerState power, ConnectionMode mode,
                               Transport transport)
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
    if (!on_bluetooth(mode))
        return transport == TRANSPORT_WIRELESS ? STATE_RUN_WIRELESS : STATE_RUN;
    return transport == TRANSPORT_CABLE ? STATE_RUN : STATE_COMPANION;
}

static bool is_running(RunState state)
{
    return state >= STATE_RUN && state <= STATE_RAW;
}

bool can_resume(RunState from, RunState to)
{
    if (from == STATE_SLEEP)
        return is_running(to);
    return is_running(from) && is_running(to) && from != to;
}
