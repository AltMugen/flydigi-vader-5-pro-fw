#include "power.h"
#include "system/battery_state.h"
#include "system/mode_switch.h"
#include "driver/board.h"
#include "settings.h"
#include "system/sleep.h"
#include "sleep_policy.h"
#include "status.h"
#include "driver/timebase.h"
#include "driver/delay.h"
#include "haptics/motor.h"
#include "haptics/pulse.h"
#include "protocol/output.h"
#include "display/display.h"
#include "display/indication.h"
#include "storage/sleep.h"

enum {
    /* Between parking the pins and leaving standby. */
    STANDBY_EXIT_DELAY_MS = 200,
    /* What the display board is given to wake before it is talked to. */
    DISPLAY_WAKE_DELAY_MS = 20,
};

/* device_power is the PowerState the rest of the firmware is told;
 * previous_power is the one stop_controller() last acted on. */
static uint8_t device_power, previous_power, suspending;
static uint8_t was_connected;

void stop_effects(void)
{
    silence_grips();
    board_wake();
    delay_ms(DISPLAY_WAKE_DELAY_MS);
}

/* Shuts the outputs and the board down when the new PowerState is standby. */
static void stop_controller(PowerState power)
{
    if (power != DEVICE_STANDBY)
        return;
    clear_output();
    play_pulse((Pulse){.type = PULSE_CANCEL});
    stop_effects();
    pins_power_down();
}

uint8_t power_state(void)
{
    return device_power;
}

void power_idle(void)
{
    process_power_requests();
}

void power_normal(void)
{
    previous_power = UINT8_MAX;
}

void power_init(void)
{
    battery_state_init();
    init_sleep();
    if (battery_state() == POWER_SLEEP) {
        device_power = DEVICE_RESUMING;
        previous_power = DEVICE_RESUMING;
        status_power(DEVICE_RESUMING);
    } else {
        set_battery_state(POWER_ACTIVE);
    }
    suspending = 0;
    mode_switch_init();
    was_connected = 0;
    status_power(DEVICE_ON);
}

static inline void update_standby(Inputs *inputs)
{
    uint8_t inactive = controller_inactive();
    uint8_t charging = device_status()->charging;
    uint8_t cable = device_status()->cable;
    uint8_t connected = device_status()->connected;
    PowerState next =
        low_power_needed(!!cable, !!connected, inactive ^ 1, charging) ? DEVICE_STANDBY : DEVICE_ON;
    if (previous_power != next) {
        stop_controller(next);
        previous_power = next;
    }
    device_power = next;
    status_power(next);
}

/* Ends standby when Home is pressed or the charger is taken away, and says
 * whether it did. */
static bool standby_poll(const Inputs *inputs)
{
    uint8_t home = inputs ? inputs->controls.buttons.home : 0;
    uint8_t cable = device_status()->cable;
    uint8_t charging = device_status()->charging;
    if (cable)
        was_connected = device_status()->connected != 0;
    if (just_unplugged(was_connected, cable, charging)) {
        cancel_disconnect();
        was_connected = 0;
        return false;
    }
    uint8_t action = wake_action(device_power == DEVICE_STANDBY, cable, charging, home);
    if (!action)
        return false;
    suspending = 1;
    pins_standby();
    delay_ms(STANDBY_EXIT_DELAY_MS);
    if (action == STANDBY_RESTART) {
        save_sleep_state(SAVED_QUICK);
        request_reboot();
    } else {
        suspending = 0;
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

void power_update(Inputs *inputs)
{
    process_power_requests();
    if (device_status()->cable && device_status()->connected) {
        was_connected = 1;
        cancel_disconnect();
    }
    if (mode_switch_poll())
        return;

    poll_sleep_button(inputs->controls.buttons.home);
    if (battery_state() == POWER_SLEEP)
        return;
    disconnect_poll();
    if (battery_state() == POWER_SLEEP || suspending)
        return;
    if (standby_poll(inputs))
        return;

    update_standby(inputs);
    activity_update(inputs);
    second_tick(inputs);
}
