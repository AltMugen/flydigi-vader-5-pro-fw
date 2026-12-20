#ifndef MAIN_SLEEP_POLICY_H
#define MAIN_SLEEP_POLICY_H

#include <stdint.h>

typedef struct {
    uint8_t active;
    uint32_t deadline;
} HoldTimer;

typedef struct {
    uint16_t ticks;
} DisconnectTimer;

enum { HOLD_IDLE, HOLD_STARTED, HOLD_DONE };
enum { POWER_KEEP, POWER_QUICK_START, POWER_STANDBY };
enum { SLEEP_IDLE, SLEEP_USER, SLEEP_BATTERY, SLEEP_LINK, SLEEP_UNPLUGGED };
enum { SAVED_IDLE = 1, SAVED_WAKE, SAVED_UNPLUGGED, SAVED_RESUME, SAVED_QUICK };
enum { POWER_BOOT = 1, POWER_ACTIVE, POWER_LOW, POWER_CRITICAL, POWER_SLEEP };

uint8_t wake_action(uint8_t low_power, uint8_t cable, uint8_t low, uint8_t home);
uint8_t just_unplugged(uint8_t was_connected, uint8_t cable, uint8_t low);
uint8_t low_power_needed(uint8_t forced, uint8_t cable, uint8_t connected, uint8_t active,
                         uint8_t low);
void hold_init(HoldTimer *timer);
uint8_t hold_start(HoldTimer *timer, uint32_t now);
uint8_t hold_poll(HoldTimer *timer, uint8_t held, uint32_t now);
void disconnect_init(DisconnectTimer *timer);
void disconnect_update(DisconnectTimer *timer, uint8_t mode, uint8_t transport, uint8_t before,
                       uint8_t after);
void disconnect_cancel(DisconnectTimer *timer);
uint8_t disconnect_tick(DisconnectTimer *timer);
uint32_t idle_seconds(uint8_t minutes, uint8_t linked);
uint8_t saved_state(uint8_t reason);
uint8_t standby_needed(uint8_t state, uint8_t low);

void power_level_init(void);
uint8_t power_level(void);
void set_power_level(uint8_t level);

#endif
