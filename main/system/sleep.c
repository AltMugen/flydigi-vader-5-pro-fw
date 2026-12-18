#include "scheduler.h"
#include "lighting/indication.h"
#include "protocol/output.h"
#include "system/sleep.h"
#include "sleep_policy.h"
#include "power.h"
#include "settings.h"
#include "status.h"
#include "driver/delay.h"
#include "storage/sleep.h"
#include "haptics/pulse.h"
#include "haptics/motor.h"

static uint32_t timeout, remaining;
static HoldTimer button;
static uint16_t disconnect;

static inline void reload(void)
{
    uint8_t minutes = settings()->global.sleep_minutes;
    timeout = idle_seconds(minutes, link_state()->link == 1);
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

void reset_sleep_timer(void)
{
    reload();
}

void activity_update(const Inputs *inputs)
{
    if (power_level() == POWER_SLEEP || startup_stage() || !link_state()->transport
            || power_state() == 1 || !timeout)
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
    delay_ms(50);
    request_reboot();
}

void inactivity_tick(void)
{
    if (power_level() == POWER_SLEEP || startup_stage() || !link_state()->transport
            || power_state() == 1 || !timeout)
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
        delay_ms(600);
        begin_sleep(SLEEP_USER);
    }
}

void remember_resume(void)
{
    save_sleep_state(SAVED_WAKE);
}
