#include "status.h"
#include "sleep_policy.h"

enum {
    /* The controller sleeps when the sleep button is let go, or after it
     * has been held this long. */
    SLEEP_HOLD_MS = 6000,
    /* Calls of disconnect_tick() between a lost link and sleep. */
    DISCONNECT_TICKS = 500,
    /* Idle time before sleep without a link, and with one when the setting
     * is 0. */
    UNLINKED_IDLE_S = 60,
    DEFAULT_IDLE_S = 900,
    /* The sleep setting, in minutes, that turns the idle timer off. */
    SLEEP_MINUTES_NEVER = 0xff,
    SECONDS_PER_MINUTE = 60,
};

uint8_t wake_action(uint8_t low_power, uint8_t cable, uint8_t charging, uint8_t home)
{
    if (!low_power)
        return STANDBY_STAY;
    if (home)
        return STANDBY_RESTART;
    if (!cable && !charging)
        return STANDBY_SLEEP;
    return STANDBY_STAY;
}

uint8_t just_unplugged(uint8_t was_connected, uint8_t cable, uint8_t charging)
{
    return was_connected && !cable && !charging;
}

uint8_t low_power_needed(uint8_t cable, uint8_t connected, uint8_t active, uint8_t charging)
{
    if (cable && connected)
        return 1;
    return !active && charging;
}

void hold_init(HoldTimer *timer)
{
    timer->active = 0;
    timer->deadline = 0;
}

uint8_t hold_start(HoldTimer *timer, uint32_t now)
{
    if (timer->active)
        return HOLD_IDLE;
    timer->active = 1;
    timer->deadline = now + SLEEP_HOLD_MS;
    return HOLD_STARTED;
}

uint8_t hold_poll(HoldTimer *timer, uint8_t held, uint32_t now)
{
    if (!timer->active)
        return HOLD_IDLE;
    if (held && (int32_t)(now - timer->deadline) < 0)
        return HOLD_IDLE;
    timer->active = 0;
    return HOLD_DONE;
}

void disconnect_init(DisconnectTimer *timer)
{
    if (timer)
        timer->ticks = 0;
}

void disconnect_update(DisconnectTimer *timer, uint8_t mode, uint8_t transport, uint8_t before,
                       uint8_t after)
{
    if (!timer)
        return;
    if (mode == CONNECTION_SWITCH ||
        (mode == CONNECTION_BLUETOOTH && transport == TRANSPORT_WIRELESS)) {
        if (before == LINK_CONNECTED && after != LINK_CONNECTED && after != LINK_UNSYNCED)
            timer->ticks = DISCONNECT_TICKS;
    }
}

void disconnect_cancel(DisconnectTimer *timer)
{
    if (timer)
        timer->ticks = 0;
}

uint8_t disconnect_tick(DisconnectTimer *timer)
{
    if (!timer || !timer->ticks)
        return 0;
    return --timer->ticks == 0;
}

uint32_t idle_seconds(uint8_t minutes, uint8_t linked)
{
    if (!linked)
        return UNLINKED_IDLE_S;
    if (!minutes)
        return DEFAULT_IDLE_S;
    if (minutes == SLEEP_MINUTES_NEVER)
        return 0;
    return SECONDS_PER_MINUTE * minutes;
}

uint8_t saved_state(uint8_t reason)
{
    if (reason == SLEEP_UNPLUGGED)
        return SAVED_UNPLUGGED;
    return reason == SLEEP_USER ? SAVED_WAKE : SAVED_IDLE;
}

uint8_t standby_needed(uint8_t state, uint8_t charging)
{
    if (state == SAVED_IDLE || state == SAVED_UNPLUGGED)
        return 1;
    return state == SAVED_WAKE && !charging;
}

static uint8_t level;

void power_level_init(void)
{
    level = POWER_BOOT;
}

uint8_t power_level(void)
{
    return level;
}

void set_power_level(uint8_t value)
{
    if (level != value)
        level = value;
}
