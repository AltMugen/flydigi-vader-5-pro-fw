#include "system/power_state.h"
#include "system/battery_state.h"
#include "system/mode_switch.h"
#include "system/modes.h"
#include "system/companion_power.h"
#include "system/reboot.h"
#include "system/sleep.h"
#include "system/sleep_policy.h"
#include "system/status.h"
#include "driver/delay.h"
#include "driver/power_pins.h"
#include "driver/pwm.h"
#include "driver/timebase.h"
#include "haptics/motor.h"
#include "haptics/pulse.h"
#include "protocol/rumble.h"
#include "storage/sleep.h"

enum {
    /* Between parking the pins and leaving standby. */
    STANDBY_EXIT_DELAY_MS = 200,
    /* What the display board is given to wake before it is talked to. */
    DISPLAY_WAKE_DELAY_MS = 20,
    /* In place of the PowerState last acted on: act on the next one. */
    NO_POWER_STATE = UINT8_MAX,
};

static struct {
    /* What the rest of the firmware is told. */
    PowerState told;
    /* The PowerState stop_controller() was last called for, or
     * NO_POWER_STATE after power_normal(). */
    uint8_t acted_on;
    /* Standby is being left: the pins are parked and a restart or sleep is
     * on its way, so the rest of power_update() is skipped. */
    bool suspending;
    /* DeviceStatus.connected was set the last time its cable was. */
    bool was_connected;
} power;

void stop_effects(void)
{
    silence_grips();
    pwm_stop_grips();
    delay_ms(DISPLAY_WAKE_DELAY_MS);
}

/* Shuts the outputs and the board down when the new PowerState is standby. */
static void stop_controller(PowerState next)
{
    if (next != DEVICE_STANDBY)
        return;
    clear_output();
    play_pulse((Pulse){.type = PULSE_CANCEL});
    stop_effects();
    pins_power_down();
}

uint8_t power_state(void)
{
    return power.told;
}

void power_idle(void)
{
    process_power_requests();
}

void power_normal(void)
{
    power.acted_on = NO_POWER_STATE;
}

void power_init(void)
{
    battery_state_init();
    init_sleep();
    if (battery_state() == POWER_SLEEP) {
        power.told = DEVICE_RESUMING;
        power.acted_on = DEVICE_RESUMING;
        status_power(DEVICE_RESUMING);
    } else {
        set_battery_state(POWER_ACTIVE);
    }
    power.suspending = false;
    mode_switch_init();
    power.was_connected = false;
    status_power(DEVICE_ON);
}

/* Asks the sleep policy whether the controller belongs in standby, and shuts
 * it down when that is new. */
static void update_standby(void)
{
    const DeviceStatus *status = device_status();
    bool active = !controller_inactive();
    PowerState next = low_power_needed(status->cable, status->connected, active, status->charging)
                          ? DEVICE_STANDBY
                          : DEVICE_ON;
    if (power.acted_on != next) {
        stop_controller(next);
        power.acted_on = next;
    }
    power.told = next;
    status_power(next);
}

/* Ends standby when Home is pressed or the charger is taken away, and says
 * whether it did. */
static bool standby_poll(const Inputs *inputs)
{
    bool home = inputs ? inputs->controls.buttons.home : false;
    bool cable = device_status()->cable;
    bool charging = device_status()->charging;
    if (cable)
        power.was_connected = device_status()->connected != 0;
    if (just_unplugged(power.was_connected, cable, charging)) {
        cancel_disconnect();
        power.was_connected = false;
        return false;
    }
    StandbyExit action = wake_action(power.told == DEVICE_STANDBY, cable, charging, home);
    if (action == STANDBY_STAY)
        return false;
    power.suspending = true;
    pins_standby();
    delay_ms(STANDBY_EXIT_DELAY_MS);
    if (action == STANDBY_RESTART) {
        save_sleep_state(SAVED_QUICK);
        request_reboot();
    } else {
        power.suspending = false;
        begin_sleep(SLEEP_UNPLUGGED);
    }
    return true;
}

/* Once a second: the idle countdown and the battery check. */
static void second_tick(const Inputs *inputs)
{
    if (!timebase.second)
        return;
    timebase.second = 0;
    inactivity_tick();
    battery_state_update(inputs->battery_level);
}

void power_update(const Inputs *inputs)
{
    process_power_requests();
    if (device_status()->cable && device_status()->connected) {
        power.was_connected = true;
        cancel_disconnect();
    }
    if (mode_switch_poll())
        return;

    poll_sleep_button(inputs->controls.buttons.home);
    if (battery_state() == POWER_SLEEP)
        return;
    disconnect_poll();
    if (battery_state() == POWER_SLEEP || power.suspending)
        return;
    if (standby_poll(inputs))
        return;

    update_standby();
    activity_update(inputs);
    second_tick(inputs);
}
