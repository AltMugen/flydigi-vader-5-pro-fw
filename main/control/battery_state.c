#include "control/battery_state.h"
#include "control/sleep.h"
#include "system/companion_power.h"
#include "system/modes.h"

enum {
    /* Seconds an empty battery is given before the controller sleeps. */
    SHUTDOWN_GRACE_S = 5,
    /* The battery counts as low at this level and below. */
    LOW_BATTERY_LEVEL = 2,
};

static struct {
    BatteryState state;
    /* What is left of the grace period while the state is POWER_CRITICAL. */
    uint8_t shutdown_seconds;
} battery;

void battery_state_init(void)
{
    battery.state = POWER_BOOT;
}

BatteryState battery_state(void)
{
    return battery.state;
}

void set_battery_state(BatteryState next)
{
    battery.state = next;
}

void battery_state_update(uint8_t level)
{
    BatteryState state = battery.state;
    if (state == POWER_CRITICAL) {
        if (!companion_powered()) {
            if (!battery.shutdown_seconds) {
                begin_sleep(SLEEP_BATTERY);
                return;
            }
            --battery.shutdown_seconds;
        } else {
            battery.shutdown_seconds = 0;
            battery.state = POWER_LOW;
        }
        return;
    }
    if (!level) {
        if (!companion_powered()) {
            battery.shutdown_seconds = SHUTDOWN_GRACE_S;
            battery.state = POWER_CRITICAL;
            --battery.shutdown_seconds;
            return;
        }
        if (state != POWER_ACTIVE)
            return;
    }
    if (state == POWER_LOW && level > LOW_BATTERY_LEVEL) {
        battery.state = POWER_ACTIVE;
    } else if (state == POWER_ACTIVE && level <= LOW_BATTERY_LEVEL) {
        battery.state = POWER_LOW;
    }
}
