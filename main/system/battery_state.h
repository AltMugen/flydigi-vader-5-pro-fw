#ifndef MAIN_BATTERY_STATE_H
#define MAIN_BATTERY_STATE_H

#include <stdint.h>

/* How much the battery allows. POWER_BOOT lasts until power_init() has run.
 * POWER_CRITICAL is an empty battery off the charger, counted down to sleep;
 * POWER_SLEEP is set by begin_sleep() for any reason and holds until the
 * restart. */
typedef enum { POWER_BOOT = 1, POWER_ACTIVE, POWER_LOW, POWER_CRITICAL, POWER_SLEEP } BatteryState;

void battery_state_init(void);
BatteryState battery_state(void);
void set_battery_state(BatteryState next);
/* Once a second, with the battery level in bars: moves between active, low
 * and critical, and puts the controller to sleep when the grace period of an
 * empty battery runs out. */
void battery_state_update(uint8_t level);

#endif
