#include "system/sleep.h"
#include "base/clock.h"
#include "system/battery_state.h"
#include "system/power_state.h"
#include "system/reboot.h"
#include "system/stage.h"
#include "system/settings.h"
#include "system/sleep_policy.h"
#include "system/status.h"
#include "system/transitions.h"
#include "driver/pins.h"
#include "driver/power_pins.h"
#include "display/indication.h"
#include "haptics/notify.h"
#include "storage/sleep.h"

enum {
    /* After the sleep state is saved, before the restart is requested. */
    SLEEP_SAVE_DELAY_MS = 50,
    /* After the board's power is cut by the sleep button. */
    BOARD_OFF_DELAY_MS = 600,
    /* Removing the saved sleep state at boot: attempts, and the wait before
     * each is read back. */
    CLEAR_TRIES = 3,
    CLEAR_DELAY_MS = 10,
};

/* The sleep button is held and its countdown has begun. */
static const Pulse sleep_pulse = {
    .type = PULSE_CUSTOM, .left = 200, .right = 200, .on_ms = 200, .off_ms = 0, .repeat = 1};

static struct {
    /* The idle timer, in seconds: what it starts from, 0 when the sleep
     * setting turns it off, and what is left. */
    uint32_t timeout, remaining;
    /* The sleep button, from request_sleep() until it is let go. */
    HoldTimer button;
    /* The countdown from a lost link to sleep. */
    DisconnectTimer disconnect;
    /* What check_boot_reason() found saved by the last sleep, until boot.c
     * takes it. init_sleep() leaves these alone. */
    bool resume, quick;
} sleep_state;

static void reload(void)
{
    uint8_t minutes = settings()->global.sleep_minutes;
    sleep_state.timeout = idle_seconds(minutes, device_status()->link == LINK_CONNECTED);
    sleep_state.remaining = sleep_state.timeout;
}

void init_sleep(void)
{
    reload();
    hold_init(&sleep_state.button);
    disconnect_init(&sleep_state.disconnect);
}

void reset_inactivity(void)
{
    reload();
}

/* The idle timer counts only off the cable, in the normal stage and out of
 * standby, and not at all when the sleep setting turns it off. */
static bool idle_timer_runs(void)
{
    return battery_state() != POWER_SLEEP && startup_stage() == STAGE_NORMAL &&
           device_status()->transport != TRANSPORT_CABLE && power_state() != DEVICE_STANDBY &&
           sleep_state.timeout;
}

void activity_update(const Inputs *inputs)
{
    if (!idle_timer_runs())
        return;
    if (inputs && inputs->changed)
        reload();
}

void link_changed(ConnectionMode mode, uint8_t transport, uint8_t old_link, LinkStatus new_link)
{
    disconnect_update(&sleep_state.disconnect, mode, transport, old_link, new_link);
}

void cancel_disconnect(void)
{
    disconnect_cancel(&sleep_state.disconnect);
}

void begin_sleep(SleepReason reason)
{
    SavedSleep state = saved_state(reason);
    set_battery_state(POWER_SLEEP);
    silence_outputs();
    stop_effects();
    save_sleep_state(state);
    delay_ms(SLEEP_SAVE_DELAY_MS);
    request_reboot();
}

void inactivity_tick(void)
{
    if (!idle_timer_runs())
        return;

    if (sleep_state.remaining)
        --sleep_state.remaining;
    else
        begin_sleep(SLEEP_IDLE);
}

void disconnect_poll(void)
{
    if (disconnect_tick(&sleep_state.disconnect))
        begin_sleep(SLEEP_LINK);
}

void request_sleep(void)
{
    if (hold_start(&sleep_state.button, ticks()) == HOLD_STARTED)
        request_pulse(sleep_pulse);
}

void poll_sleep_button(bool held)
{
    if (hold_poll(&sleep_state.button, held, ticks()) == HOLD_DONE) {
        mute_output(true);
        set_board_power(false);
        delay_ms(BOARD_OFF_DELAY_MS);
        begin_sleep(SLEEP_USER);
    }
}

void remember_resume(void)
{
    save_sleep_state(SAVED_WAKE);
}

void check_boot_reason(bool wake)
{
    SavedSleep state = SAVED_NOTHING;
    if (wake)
        return;
    SavedSleep check = SAVED_NOTHING;
    if (!load_sleep_state(&state) || state == SAVED_NOTHING)
        return;

    /* Only interpret a saved state once its removal has been verified. */
    for (uint8_t tries = 0; tries < CLEAR_TRIES; ++tries) {
        clear_sleep_state();
        delay_ms(CLEAR_DELAY_MS);
        if (load_sleep_state(&check) && check == SAVED_NOTHING) {
            if (state == SAVED_RESUME)
                sleep_state.resume = true;
            else if (state == SAVED_QUICK)
                sleep_state.quick = true;
            else if (state == SAVED_IDLE || state == SAVED_UNPLUGGED) {
                save_sleep_state(SAVED_RESUME);
                enter_standby();
            }
            return;
        }
    }
}

bool take_resume_flag(void)
{
    bool flag = sleep_state.resume;
    sleep_state.resume = false;
    return flag;
}

bool take_quick_flag(void)
{
    bool flag = sleep_state.quick;
    sleep_state.quick = false;
    return flag;
}

void resume_boot(bool wake)
{
    if (wake && standby_needed(SAVED_WAKE, device_status()->charging)) {
        save_sleep_state(SAVED_RESUME);
        enter_standby();
    }
}
