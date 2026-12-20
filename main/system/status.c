#include "system/status.h"
#include "system/power_state.h"
#include "system/stage.h"

static DeviceStatus status;

const DeviceStatus *device_status(void)
{
    return &status;
}

void status_transport(Transport transport)
{
    status.transport = transport & 15;
}

void status_connected(bool connected)
{
    status.connected = connected;
}

void status_mode(ConnectionMode mode)
{
    status.mode = mode;
}

void status_link(LinkStatus link)
{
    status.link = link;
}

void status_stage(StartupStage stage)
{
    status.stage = stage;
}

void status_power(PowerState power)
{
    status.power = power;
}

void status_resume(bool resume)
{
    status.resume = resume;
}

void status_active(bool active)
{
    status.active = active;
}

void status_charging(bool charging)
{
    status.charging = charging;
}

void status_cable(bool cable)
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

void status_battery_level(bool sampled)
{
    status.battery_level = sampled;
}

void status_flags(bool flags)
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
