#ifndef MAIN_STATUS_H
#define MAIN_STATUS_H

#include "system/modes.h"
#include <stdbool.h>
#include <stdint.h>

/* What the controller knows about its link, its power and its battery. One
 * copy, in status.c: everyone reads it through device_status() and changes it
 * with the function named after the field.
 *
 * active is set while the controller is switched on and clear while it only
 * shows that it is charging; charging is set while the display board reports
 * power from the cable or the dock; cable and connected are what the dock
 * reports. stage is the scheduler's startup stage. resume is set from a wake-up
 * until the boot code has seen that the controller really is meant to start. battery_level is set
 * once the battery has been sampled. */
typedef struct {
    ConnectionMode mode;
    Transport transport;
    LinkStatus link;
    StartupStage stage;
    PowerState power;
    uint8_t resume;
    uint8_t active, charging, cable, connected;
    uint8_t percent, battery_step, battery_level;
    uint8_t flags, extra;
} DeviceStatus;

const DeviceStatus *device_status(void);
void status_mode(uint8_t mode);
void status_transport(uint8_t transport);
void status_link(uint8_t link);
void status_stage(uint8_t stage);
void status_power(uint8_t power);
void status_resume(uint8_t resume);
void status_active(uint8_t active);
void status_charging(uint8_t charging);
void status_cable(uint8_t cable);
void status_connected(uint8_t connected);
void status_percent(uint8_t percent);
void status_battery_step(uint8_t step);
void status_battery_level(uint8_t level);
void status_flags(uint8_t flags);
void status_extra(uint8_t extra);
void status_refresh(void);
uint32_t battery_status(void);
uint8_t power_state(void);

#endif
