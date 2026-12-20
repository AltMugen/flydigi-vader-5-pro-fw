#include "display/policy.h"

static const DisplayMode display_for_mode[IND_UNSET] = {
    [IND_IDLE] = DISPLAY_IDLE,          [IND_DOCK_CONNECTED] = DISPLAY_OFF,
    [IND_CHARGING] = DISPLAY_PROFILE,   [IND_CHARGING_LOW] = DISPLAY_PROFILE,
    [IND_DOCK_CHARGING] = DISPLAY_DOCK, [IND_DOCK_LIGHTS] = DISPLAY_DOCK,
};

bool policy_profile_active(const DeviceStatus *state)
{
    if (!state->active && state->charging)
        return false;
    return state->link == LINK_CONNECTED ||
           (on_dongle(state->mode) && state->transport == TRANSPORT_CABLE);
}

bool policy_dock_lights(IndicationMode mode)
{
    return mode == IND_DOCK_CHARGING || mode == IND_DOCK_LIGHTS;
}

IndicationMode choose_indication(const DockState *dock, const DeviceStatus *state, bool *on_dock)
{
    bool holds_device = dock->first || dock->second;

    *on_dock = false;
    if (state->active) {
        if (dock->active) {
            *on_dock = true;
            if (dock->connected)
                return IND_DOCK_CONNECTED;
            return holds_device ? IND_DOCK_CHARGING : IND_CHARGING;
        }
        return state->charging && state->transport != TRANSPORT_CABLE ? IND_CHARGING_LOW
                                                                      : IND_CHARGING;
    }
    if (dock->active && dock->connected)
        return IND_DOCK_CONNECTED;
    if (dock->active && holds_device)
        return IND_DOCK_LIGHTS;
    return state->charging ? IND_IDLE : IND_UNSET;
}

DisplayMode choose_display(IndicationMode mode, const DeviceStatus *state)
{
    if (mode == IND_DOCK_CONNECTED)
        return DISPLAY_OFF;
    if (policy_dock_lights(mode))
        return DISPLAY_DOCK;
    if (policy_profile_active(state))
        return DISPLAY_PROFILE;
    if (mode == IND_UNSET)
        mode = state->extra;
    return mode < IND_UNSET ? display_for_mode[mode] : DISPLAY_PROFILE;
}
