#include "scheduler.h"
#include "status.h"
#include <string.h>

static DeviceStatus status;

DeviceStatus *device_status(void)
{
    return &status;
}

void status_mode(uint8_t mode)
{
    if (status.mode != mode)
        status.mode = mode;
}

void status_transport(uint8_t transport)
{
    if (status.transport != transport)
        status.transport = transport;
}

void status_startup(uint8_t stage)
{
    if (status.startup != stage)
        status.startup = stage;
}

void status_power(uint8_t power)
{
    if (status.power != power)
        status.power = power;
}

void status_link(uint8_t link)
{
    if (status.link != link)
        status.link = link;
}

void status_charging(uint8_t charging)
{
    status.charging = charging;
}

void status_battery_low(uint8_t low)
{
    status.battery_low = low;
}

void status_cable(uint8_t cable)
{
    status.cable = cable;
}

void status_connected(uint8_t connected)
{
    status.connected = connected != 0;
}

void status_percent(uint8_t percent)
{
    status.percent = percent;
}

void status_battery_level(uint8_t level)
{
    status.battery_level = level;
}

void status_flags(uint8_t flags)
{
    status.flags = flags;
}

void status_refresh(void)
{
    const LinkState *state = link_state();
    status_mode(state->mode);
    status_transport(state->transport);
    status_startup(startup_stage());
    status_power(power_state());
    status_link(state->link);
    status_charging(state->charging);
    status_battery_low(state->battery_low);
    status_cable(state->cable);
    status_percent(state->percent);
    status_flags(state->flags);
}

void status_init(void)
{
    memset(&status, 0, sizeof(status));
    status_refresh();
    status_battery_level(0);
}
