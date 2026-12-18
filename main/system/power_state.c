#include "power.h"
#include "events.h"
#include "settings.h"
#include "system/sleep.h"
#include "sleep_policy.h"
#include "status.h"
#include "timebase.h"
#include "driver/delay.h"
#include "lighting/display.h"
#include "lighting/indication.h"
#include "storage/sleep.h"

static uint8_t low_power, previous_power, suspending, switching, waiting_display;
static uint32_t deadline, display_sequence;
static uint8_t interlock, was_connected, shutdown_seconds;

uint8_t power_state(void)
{
    return low_power;
}

uint8_t power_interlock(void)
{
    return interlock;
}

void power_idle(void)
{
    process_power_requests();
}

void release_interlock(uint8_t power, uint8_t link)
{
    if (interlock && !(power & 15) && !link)
        interlock = 0;
}

int resume_pending(void)
{
    return switching;
}

void notify_mode_change(uint8_t mode, uint8_t previous, uint8_t current)
{
    if (switching)
        return;
    switching = 1;
    waiting_display = 1;
    deadline = ticks() + 50;
    display_sequence = start_display(DISPLAY_OFF);
    queue_mode_switch(mode);
    mute_output(1);
}

void power_normal(void)
{
    previous_power = UINT8_MAX;
}

void power_init(void)
{
    power_level_init();
    init_sleep();
    if (power_level() == POWER_SLEEP) {
        low_power = 2;
        previous_power = 2;
        status_power(2);
    } else {
        set_power_level(POWER_ACTIVE);
    }
    companion_power_init();
    suspending = 0;
    switching = 0;
    waiting_display = 0;
    deadline = 0;
    display_sequence = 0;
    interlock = 0;
    was_connected = 0;
    status_power(0);
}

static inline void check_battery(uint8_t level)
{
    uint8_t power = power_level();
    if (power == POWER_CRITICAL) {
        if (!companion_powered()) {
            record_event(13, shutdown_seconds, 0);
            if (!shutdown_seconds) {
                begin_sleep(SLEEP_BATTERY);
                return;
            }
            --shutdown_seconds;
        } else {
            shutdown_seconds = 0;
            set_power_level(POWER_LOW);
            record_event(12, 1, 0);
        }
        return;
    }
    if (!level) {
        if (!companion_powered()) {
            shutdown_seconds = 5;
            set_power_level(POWER_CRITICAL);
            record_event(12, 1, 0);
            record_event(13, shutdown_seconds, 0);
            --shutdown_seconds;
            return;
        }
        if (power != POWER_ACTIVE)
            return;
    }
    if (power == POWER_LOW && level > 2) {
        set_power_level(POWER_ACTIVE);
        record_event(12, 0, 0);
    } else if (power == POWER_ACTIVE && level <= 2) {
        set_power_level(POWER_LOW);
        record_event(12, 1, 0);
    }
}

static inline void update_standby(Inputs *inputs)
{
    uint8_t inactive = charging_inactive(inputs);
    uint8_t low = link_state()->battery_low || interlock;
    uint8_t cable = link_state()->cable;
    uint8_t connected = device_status()->connected;
    uint8_t next = low_power_needed(!!interlock, !!cable, !!connected, inactive ^ 1, low) != 0;
    if (previous_power != next) {
        stop_controller(next);
        previous_power = next;
    }
    low_power = next;
    status_power(next);
}

void power_update(Inputs *inputs)
{
    watch_power_input(inputs);
    process_power_requests();
    if (link_state()->cable && device_status()->connected) {
        was_connected = 1;
        cancel_disconnect();
    }
    if (waiting_display) {
        if (!display_ready(DISPLAY_OFF, display_sequence) && (int32_t)(ticks() - deadline) < 0)
            return;
        waiting_display = 0;
        power_cut();
        remember_resume();
        reboot_after(600);
        return;
    }

    poll_sleep_button(inputs ? inputs->controls.buttons.home : 0);
    if (power_level() == POWER_SLEEP)
        return;
    disconnect_poll();
    if (power_level() == POWER_SLEEP || suspending)
        return;

    uint8_t home = inputs ? inputs->controls.buttons.home : 0;
    uint8_t cable = link_state()->cable;
    uint8_t low = link_state()->battery_low || interlock;
    if (cable)
        was_connected = device_status()->connected != 0;
    if (!just_unplugged(was_connected, cable, low)) {
        uint8_t action = wake_action(low_power == 1, cable, low, home);
        if (action) {
            suspending = 1;
            pins_standby();
            delay_ms(200);
            if (action == POWER_QUICK_START) {
                save_sleep_state(SAVED_QUICK);
                request_reboot();
            } else {
                suspending = 0;
                begin_sleep(SLEEP_UNPLUGGED);
            }
            return;
        }
    } else {
        cancel_disconnect();
        was_connected = 0;
    }

    update_standby(inputs);
    activity_update(inputs);
    if (timebase.second) {
        timebase.second = 0;
        inactivity_tick();
        check_battery(inputs->battery_level);
    }
}
