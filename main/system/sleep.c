#include "sleep.h"
#include "driver/board.h"
#include "power.h"
#include "scheduler.h"
#include "settings.h"
#include "sleep_policy.h"
#include "status.h"
#include "driver/delay.h"
#include "driver/pins.h"
#include "haptics/motor.h"
#include "haptics/pulse.h"
#include "display/indication.h"
#include "protocol/output.h"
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

static uint32_t timeout, remaining;
static HoldTimer button;
static DisconnectTimer disconnect;
static uint8_t resume, quick;

static inline void reload(void)
{
    uint8_t minutes = settings()->global.sleep_minutes;
    timeout = idle_seconds(minutes, device_status()->link == LINK_CONNECTED);
    remaining = timeout;
}

void init_sleep(void)
{
    reload();
    hold_init(&button);
    disconnect_init(&disconnect);
}

void reset_inactivity(void)
{
    reload();
}

/* The same as reset_inactivity(), and no longer called. The name stays until
 * sleep.h can change. */
void reset_sleep_timer(void)
{
    reset_inactivity();
}

/* The idle timer counts only off the cable, in the normal stage and out of
 * standby, and not at all when the sleep setting turns it off. */
static bool idle_timer_runs(void)
{
    return power_level() != POWER_SLEEP && !startup_stage() && device_status()->transport &&
           power_state() != DEVICE_STANDBY && timeout;
}

void activity_update(const Inputs *inputs)
{
    if (!idle_timer_runs())
        return;
    if (inputs && inputs->changed)
        reload();
}

void link_changed(uint8_t mode, uint8_t transport, uint8_t old_link, uint8_t new_link)
{
    disconnect_update(&disconnect, mode, transport, old_link, new_link);
}

void cancel_disconnect(void)
{
    disconnect_cancel(&disconnect);
}

void begin_sleep(uint8_t reason)
{
    uint8_t state = saved_state(reason);
    set_power_level(POWER_SLEEP);
    clear_output();
    play_pulse((Pulse){.type = 1});
    stop_effects();
    save_sleep_state(state);
    delay_ms(SLEEP_SAVE_DELAY_MS);
    request_reboot();
}

void inactivity_tick(void)
{
    if (!idle_timer_runs())
        return;

    if (remaining)
        --remaining;
    else
        begin_sleep(SLEEP_IDLE);
}

void disconnect_poll(void)
{
    if (disconnect_tick(&disconnect))
        begin_sleep(SLEEP_LINK);
}

void request_sleep(void)
{
    if (hold_start(&button, ticks()) == HOLD_STARTED)
        play_pulse((Pulse){0, 200, 200, 200, 0, 1});
}

void poll_sleep_button(uint8_t held)
{
    if (hold_poll(&button, held, ticks()) == HOLD_DONE) {
        mute_output(1);
        set_board_power(0);
        delay_ms(BOARD_OFF_DELAY_MS);
        begin_sleep(SLEEP_USER);
    }
}

void remember_resume(void)
{
    save_sleep_state(SAVED_WAKE);
}

void check_boot_reason(uint8_t wake)
{
    uint8_t state = 0;
    if (wake)
        return;
    uint8_t check = 0;
    if (!load_sleep_state(&state) || !state)
        return;

    /* Only interpret a saved state once its removal has been verified. */
    for (uint8_t tries = 0; tries < CLEAR_TRIES; ++tries) {
        clear_sleep_state();
        delay_ms(CLEAR_DELAY_MS);
        if (load_sleep_state(&check) && !check) {
            if (state == SAVED_RESUME)
                resume = 1;
            else if (state == SAVED_QUICK)
                quick = 1;
            else if (state == SAVED_IDLE || state == SAVED_UNPLUGGED) {
                save_sleep_state(SAVED_RESUME);
                enter_standby();
            }
            return;
        }
    }
}

uint8_t take_resume_flag(void)
{
    uint8_t flag = resume;
    resume = 0;
    return flag;
}

uint8_t take_quick_flag(void)
{
    uint8_t flag = quick;
    quick = 0;
    return flag;
}

void resume_boot(uint8_t wake)
{
    if (wake && standby_needed(SAVED_WAKE, device_status()->charging)) {
        save_sleep_state(SAVED_RESUME);
        enter_standby();
    }
}
