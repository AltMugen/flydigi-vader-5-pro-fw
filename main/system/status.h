#ifndef MAIN_STATUS_H
#define MAIN_STATUS_H

#include <stdbool.h>
#include <stdint.h>

/* How the controller reaches its host. The switch on the back selects the
 * dongle, Bluetooth or NS position; a shortcut in the Bluetooth position
 * swaps between the two Bluetooth modes. Modes 3 and 4 are accepted from the
 * host and stored as modes 1 and 2. */
enum {
    CONNECTION_DONGLE = 1, /* the 2.4 GHz receiver, or the cable */
    CONNECTION_BLUETOOTH,  /* pairs as an Xbox Wireless Controller */
    CONNECTION_DONGLE_ALIAS,
    CONNECTION_BLUETOOTH_ALIAS,
    CONNECTION_SWITCH,    /* the NS position */
    CONNECTION_FLASHPLAY, /* Bluetooth for the phone app; the manual's Flashplay mode */
    CONNECTION_LAST = CONNECTION_FLASHPLAY
};

enum { SWITCH_AT_DONGLE = 1, SWITCH_AT_BLUETOOTH, SWITCH_AT_NS };

/* TRANSPORT_INJECTED comes only from the test command that sets the link
 * state by hand; the scheduler stays in its boot state while it is set. */
enum { TRANSPORT_CABLE, TRANSPORT_WIRELESS, TRANSPORT_INJECTED };

/* Without a peer, connected, or paired with a peer that is not answering yet. */
enum { LINK_SEARCHING, LINK_CONNECTED, LINK_UNSYNCED };

static inline bool on_dongle(uint8_t mode)
{
    return mode == CONNECTION_DONGLE || mode == CONNECTION_DONGLE_ALIAS;
}

static inline bool on_bluetooth(uint8_t mode)
{
    return mode == CONNECTION_BLUETOOTH || mode == CONNECTION_BLUETOOTH_ALIAS;
}

/* active is set while the controller is switched on and clear while it only
 * shows that it is charging; charging is set while the display board reports
 * power from the cable or the dock. */
typedef struct {
    uint8_t mode, transport, link, active, startup;
    uint8_t charging, cable, percent, battery_step, flags, extra;
} LinkState;

/* DeviceStatus.power. In standby the controller is off and only charges; it
 * is resuming from the moment it wakes from sleep until it is ready. */
enum { DEVICE_ON, DEVICE_STANDBY, DEVICE_RESUMING };

typedef struct {
    uint8_t mode, transport, startup, power, link;
    uint8_t active, charging, cable, connected, percent;
    uint8_t battery_level, flags;
} DeviceStatus;

void set_link_mode(uint8_t mode);
void set_transport(uint8_t transport);
void set_link(uint8_t state);
void set_resume_flag(uint8_t startup);
LinkState *link_state(void);
DeviceStatus *device_status(void);

void status_mode(uint8_t mode);
void status_transport(uint8_t transport);
void status_startup(uint8_t stage);
void status_power(uint8_t power);
void status_link(uint8_t link);
void status_active(uint8_t active);
void status_charging(uint8_t charging);
void status_cable(uint8_t cable);
void status_connected(uint8_t connected);
void status_percent(uint8_t percent);
void status_battery_level(uint8_t level);
void status_flags(uint8_t flags);
void status_refresh(void);
void status_init(void);

uint8_t power_state(void);

#endif
