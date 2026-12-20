#include "system/sleep_policy.h"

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

StandbyExit wake_action(bool standby, bool cable, bool charging, bool home)
{
    if (!standby)
        return STANDBY_STAY;
    if (home)
        return STANDBY_RESTART;
    if (!cable && !charging)
        return STANDBY_SLEEP;
    return STANDBY_STAY;
}

bool just_unplugged(bool was_connected, bool cable, bool charging)
{
    return was_connected && !cable && !charging;
}

bool low_power_needed(bool cable, bool connected, bool active, bool charging)
{
    if (cable && connected)
        return true;
    return !active && charging;
}

void hold_init(HoldTimer *timer)
{
    timer->active = false;
    timer->deadline = 0;
}

HoldEvent hold_start(HoldTimer *timer, uint32_t now)
{
    if (timer->active)
        return HOLD_IDLE;
    timer->active = true;
    timer->deadline = now + SLEEP_HOLD_MS;
    return HOLD_STARTED;
}

HoldEvent hold_poll(HoldTimer *timer, bool held, uint32_t now)
{
    if (!timer->active)
        return HOLD_IDLE;
    if (held && (int32_t)(now - timer->deadline) < 0)
        return HOLD_IDLE;
    timer->active = false;
    return HOLD_DONE;
}

void disconnect_init(DisconnectTimer *timer)
{
    if (timer)
        timer->ticks = 0;
}

void disconnect_update(DisconnectTimer *timer, ConnectionMode mode, Transport transport,
                       LinkStatus before, LinkStatus after)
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

bool disconnect_tick(DisconnectTimer *timer)
{
    if (!timer || !timer->ticks)
        return false;
    return --timer->ticks == 0;
}

uint32_t idle_seconds(uint8_t minutes, bool linked)
{
    if (!linked)
        return UNLINKED_IDLE_S;
    if (!minutes)
        return DEFAULT_IDLE_S;
    if (minutes == SLEEP_MINUTES_NEVER)
        return 0;
    return SECONDS_PER_MINUTE * minutes;
}

SavedSleep saved_state(SleepReason reason)
{
    if (reason == SLEEP_UNPLUGGED)
        return SAVED_UNPLUGGED;
    return reason == SLEEP_USER ? SAVED_WAKE : SAVED_IDLE;
}

bool standby_needed(SavedSleep state, bool charging)
{
    if (state == SAVED_IDLE || state == SAVED_UNPLUGGED)
        return true;
    return state == SAVED_WAKE && !charging;
}
