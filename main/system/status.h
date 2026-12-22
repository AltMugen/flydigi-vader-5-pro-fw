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
 * until the boot code has seen that the controller really is meant to start.
 * battery_level is set once the battery has been sampled. flags is set while
 * the last RADIO_CMD_LINK_FLAGS that was looked at is other than zero: the
 * reports are then neutral and the display board's rumble is dropped. The
 * radio chip does not send that command, only an injection by the host does.
 * extra is an IndicationMode of display/policy.h. */
typedef struct {
    ConnectionMode mode;
    Transport transport;
    LinkStatus link;
    StartupStage stage;
    PowerState power;
    bool resume;
    bool active, charging, cable, connected;
    uint8_t percent, battery_step;
    bool battery_level;
    bool flags;
    uint8_t extra;
} DeviceStatus;

const DeviceStatus *device_status(void);
void status_mode(ConnectionMode mode);
void status_transport(Transport transport);
void status_link(LinkStatus link);
void status_stage(StartupStage stage);
void status_power(PowerState power);
void status_resume(bool resume);
void status_active(bool active);
void status_charging(bool charging);
void status_cable(bool cable);
void status_connected(bool connected);
void status_percent(uint8_t percent);
void status_battery_step(uint8_t step);
void status_battery_level(bool sampled);
void status_flags(bool flags);
void status_extra(uint8_t extra);
void status_refresh(void);
uint32_t battery_status(void);

/* What power_state.c decided last. DeviceStatus.power is what the state
 * machine is asked for, which the boot code may set first. */
PowerState power_state(void);
/* For power_state.c, which calls status_power() as well. */
void set_power_state(PowerState power);

#endif
