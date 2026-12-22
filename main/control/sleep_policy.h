#ifndef MAIN_SLEEP_POLICY_H
#define MAIN_SLEEP_POLICY_H

#include "system/modes.h"
#include "storage/sleep.h"
#include <stdbool.h>
#include <stdint.h>

/* The decisions behind sleep and standby. They hold no state of their own
 * and call nothing: the timers they are given live in sleep.c. */

typedef struct {
    bool active;
    uint32_t deadline;
} HoldTimer;

typedef struct {
    uint16_t ticks;
} DisconnectTimer;

typedef enum { HOLD_IDLE, HOLD_STARTED, HOLD_DONE } HoldEvent;
/* How standby ends: the Home button restarts the controller, and taking it
 * off the charger puts it to sleep. */
typedef enum { STANDBY_STAY, STANDBY_RESTART, STANDBY_SLEEP } StandbyExit;

StandbyExit wake_action(bool standby, bool cable, bool charging, bool home);
bool just_unplugged(bool was_connected, bool cable, bool charging);
bool low_power_needed(bool cable, bool connected, bool active, bool charging);
void hold_init(HoldTimer *timer);
HoldEvent hold_start(HoldTimer *timer, uint32_t now);
HoldEvent hold_poll(HoldTimer *timer, bool held, uint32_t now);
void disconnect_init(DisconnectTimer *timer);
/* Starts the countdown when the link is lost and ends it when there is one
 * again, which moving to the cable counts as. The arguments are those of
 * link_changed() in sleep.h, 0xff included. */
void disconnect_update(DisconnectTimer *timer, ConnectionMode mode, uint8_t transport,
                       uint8_t before, LinkStatus after);
void disconnect_cancel(DisconnectTimer *timer);
bool disconnect_tick(DisconnectTimer *timer);
uint32_t idle_seconds(uint8_t minutes, bool linked);
SavedSleep saved_state(SleepReason reason);
bool standby_needed(SavedSleep state, bool charging);

#endif
