#include "system/status.h"
#include "system/power_state.h"
#include "system/stage.h"

static DeviceStatus status;

const DeviceStatus *device_status(void)
{
    return &status;
}

void status_transport(uint8_t transport)
{
    status.transport = transport & 15;
}

void status_connected(uint8_t connected)
{
    status.connected = connected != 0;
}

void status_mode(uint8_t mode)
{
    status.mode = mode;
}

void status_link(uint8_t link)
{
    status.link = link;
}

void status_stage(uint8_t stage)
{
    status.stage = stage;
}

void status_power(uint8_t power)
{
    status.power = power;
}

void status_resume(uint8_t resume)
{
    status.resume = resume;
}

void status_active(uint8_t active)
{
    status.active = active;
}

void status_charging(uint8_t charging)
{
    status.charging = charging;
}

void status_cable(uint8_t cable)
{
    status.cable = cable;
}

void status_percent(uint8_t percent)
{
    status.percent = percent;
}

void status_battery_step(uint8_t step)
{
    status.battery_step = step;
}

void status_battery_level(uint8_t level)
{
    status.battery_level = level;
}

void status_flags(uint8_t flags)
{
    status.flags = flags;
}

void status_extra(uint8_t extra)
{
    status.extra = extra;
}

/* What the dock is told about the battery: the low four bits of the charge
 * and the charging flag above them. */
uint32_t battery_status(void)
{
    return (uint8_t)((status.percent & 15) | (status.charging << 4));
}

/* The startup stage and the power state have their own owners; this copies
 * what they hold now. */
void status_refresh(void)
{
    status_stage(startup_stage());
    status_power(power_state());
}
