#include "display/icons.h"

/* What the board's transport byte carries in its low digit for the modes
 * from CONNECTION_DONGLE_ALIAS on. The other modes send 1. */
static const uint8_t mode_icons[] = {
    [CONNECTION_DONGLE_ALIAS - CONNECTION_DONGLE_ALIAS] = 2,
    [CONNECTION_BLUETOOTH_ALIAS - CONNECTION_DONGLE_ALIAS] = 2,
    [CONNECTION_SWITCH - CONNECTION_DONGLE_ALIAS] = 3,
    [CONNECTION_FLASHPLAY - CONNECTION_DONGLE_ALIAS] = 4,
};

static bool direct_mode(const DeviceStatus *s)
{
    return on_dongle(s->mode);
}

Transport icons_transport(const DeviceStatus *s, CompanionLink companion_mode)
{
    if (direct_mode(s) &&
        (s->transport == TRANSPORT_CABLE || companion_mode == COMPANION_LINK_HOST))
        return TRANSPORT_CABLE;
    return s->transport;
}

static uint8_t transport_icon(const DeviceStatus *s, const IconContext *context)
{
    Transport transport = icons_transport(s, context->companion_mode);
    uint8_t group = 0x10;
    if (transport != TRANSPORT_CABLE)
        group = direct_mode(s) ? 0x20 : 0x30;
    uint8_t index = s->mode - CONNECTION_DONGLE_ALIAS;
    return group | (index < sizeof mode_icons ? mode_icons[index] : 1);
}

static LinkStatus link_icon(const DeviceStatus *s, const IconContext *context)
{
    Transport transport = icons_transport(s, context->companion_mode);
    if (transport == TRANSPORT_CABLE && on_dongle(s->mode))
        return LINK_CONNECTED;
    return s->link;
}

bool icons_indicator(const DeviceStatus *s, const IconContext *context)
{
    if (s->resume)
        return false;
    if (!s->active && (s->charging || s->cable))
        return false;
    if (context->forced_transition)
        return true;
    if (link_icon(s, context) == LINK_CONNECTED ||
        (direct_mode(s) && context->companion_mode == COMPANION_LINK_HOST))
        return true;
    if (s->transport == TRANSPORT_CABLE)
        return true;
    /* The remote path samples the power flags again after querying the board. */
    if (!s->active && (s->charging || s->cable))
        return false;
    return true;
}

static uint8_t battery_icon(const DeviceStatus *s, const IconContext *context)
{
    uint8_t power = s->charging;
    uint8_t remote = context->companion_power;
    uint8_t level = s->percent & 15;
    if (!s->resume && s->active && s->transport != TRANSPORT_INJECTED)
        power = 0;
    else if (remote == 1 || remote == 2)
        power = remote;
    power &= 15;
    if (!s->battery_level && power == 0)
        level = 2;
    return power << 4 | level;
}

BoardDisplay compose_display(const DeviceStatus *s, const IconContext *context)
{
    BoardDisplay state;
    state.transport = transport_icon(s, context);
    state.link = link_icon(s, context);
    state.enabled = icons_indicator(s, context);
    state.battery = battery_icon(s, context);
    state.mode = context->mode;
    return state;
}
