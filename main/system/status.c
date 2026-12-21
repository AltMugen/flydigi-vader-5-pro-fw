#include "system/status.h"
#include "system/stage.h"

static struct {
    DeviceStatus device;
    /* Set by set_power_state() alone. The boot code writes the state it chose
     * to device.power only, so until the first power update the two can differ:
     * device.power then says standby and this one still on. */
    PowerState power;
} status;

const DeviceStatus *device_status(void)
{
    return &status.device;
}

void status_transport(Transport transport)
{
    status.device.transport = transport & 15;
}

void status_connected(bool connected)
{
    status.device.connected = connected;
}

void status_mode(ConnectionMode mode)
{
    status.device.mode = mode;
}

void status_link(LinkStatus link)
{
    status.device.link = link;
}

void status_stage(StartupStage stage)
{
    status.device.stage = stage;
}

void status_power(PowerState power)
{
    status.device.power = power;
}

void status_resume(bool resume)
{
    status.device.resume = resume;
}

void status_active(bool active)
{
    status.device.active = active;
}

void status_charging(bool charging)
{
    status.device.charging = charging;
}

void status_cable(bool cable)
{
    status.device.cable = cable;
}

void status_percent(uint8_t percent)
{
    status.device.percent = percent;
}

void status_battery_step(uint8_t step)
{
    status.device.battery_step = step;
}

void status_battery_level(bool sampled)
{
    status.device.battery_level = sampled;
}

void status_flags(bool flags)
{
    status.device.flags = flags;
}

void status_extra(uint8_t extra)
{
    status.device.extra = extra;
}

/* What the dock is told about the battery: the low four bits of the charge
 * and the charging flag above them. */
uint32_t battery_status(void)
{
    return (uint8_t)((status.device.percent & 15) | (status.device.charging << 4));
}

PowerState power_state(void)
{
    return status.power;
}

void set_power_state(PowerState power)
{
    status.power = power;
}

/* The startup stage has its own owner, and the power state is kept beside its
 * copy; this copies what they hold now. */
void status_refresh(void)
{
    status_stage(startup_stage());
    status_power(power_state());
}
