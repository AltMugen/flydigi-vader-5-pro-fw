#include "display/icons.h"
#include "lighting/animation.h"

static bool direct_mode(const DeviceStatus *s)
{
    return on_dongle(s->mode);
}

uint8_t icons_transport(const DeviceStatus *s, uint8_t companion_mode)
{
    if (direct_mode(s) && (!s->transport || companion_mode == 2))
        return 0;
    return s->transport;
}

static uint8_t transport_icon(const DeviceStatus *s, const IconContext *context)
{
    uint8_t transport = icons_transport(s, context->companion_mode);
    uint8_t group = 0x10;
    if (transport)
        group = direct_mode(s) ? 0x20 : 0x30;
    uint8_t index = s->mode - 3;
    return group | (index < 4 ? button_leds[index] : 1);
}

static uint8_t link_icon(const DeviceStatus *s, const IconContext *context)
{
    uint8_t transport = icons_transport(s, context->companion_mode);
    if (!transport && on_dongle(s->mode))
        return 1;
    return s->link;
}

bool icons_indicator(const DeviceStatus *s, const IconContext *context)
{
    if (s->resume == 1)
        return false;
    if (!s->active && (s->charging || s->cable))
        return false;
    if (context->forced_transition)
        return true;
    if (link_icon(s, context) == 1 || (direct_mode(s) && context->companion_mode == 2))
        return true;
    if (!s->transport)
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
    if (s->resume != 1 && s->active && s->transport != TRANSPORT_INJECTED)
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
