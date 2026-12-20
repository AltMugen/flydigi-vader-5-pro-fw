#ifndef MAIN_SYSTEM_MODES_H
#define MAIN_SYSTEM_MODES_H

#include <stdbool.h>
#include <stdint.h>

/* The values the app's modules pass each other: how the controller is
 * connected, whether it is on, why it sleeps. Types and constants only, so
 * that a file with no other tie to system/ can include it. */

/* How the controller reaches its host. The switch on the back selects the
 * dongle, Bluetooth or NS position, see SwitchPosition in base/frame.h; a
 * shortcut in the Bluetooth position swaps between the two Bluetooth modes.
 * Modes 3 and 4 are accepted from the host and stored as modes 1 and 2. */
typedef enum {
    CONNECTION_NONE,      /* only an answer: no mode was asked for */
    CONNECTION_DONGLE,    /* the 2.4 GHz receiver, or the cable */
    CONNECTION_BLUETOOTH, /* pairs as an Xbox Wireless Controller */
    CONNECTION_DONGLE_ALIAS,
    CONNECTION_BLUETOOTH_ALIAS,
    CONNECTION_SWITCH,    /* the NS position */
    CONNECTION_FLASHPLAY, /* Bluetooth for the phone app; the manual's Flashplay mode */
    CONNECTION_LAST = CONNECTION_FLASHPLAY
} ConnectionMode;

/* TRANSPORT_INJECTED comes only from the test command that sets the link
 * state by hand; the scheduler stays in its boot state while it is set. */
typedef enum { TRANSPORT_CABLE, TRANSPORT_WIRELESS, TRANSPORT_INJECTED } Transport;

/* Without a peer, connected, or paired with a peer that is not answering yet.
 * The display board and the host may also ask for LINK_LAST. What it means is
 * not known; it is stored like the others and counts as not connected. */
typedef enum { LINK_SEARCHING, LINK_CONNECTED, LINK_UNSYNCED, LINK_LAST } LinkStatus;

static inline bool on_dongle(ConnectionMode mode)
{
    return mode == CONNECTION_DONGLE || mode == CONNECTION_DONGLE_ALIAS;
}

static inline bool on_bluetooth(ConnectionMode mode)
{
    return mode == CONNECTION_BLUETOOTH || mode == CONNECTION_BLUETOOTH_ALIAS;
}

/* DeviceStatus.power: what the state machine is asked for. In standby the
 * controller is off and only charges; it is resuming from the moment it wakes
 * from sleep until it is ready. */
typedef enum { DEVICE_ON, DEVICE_STANDBY, DEVICE_RESUMING } PowerState;

/* DeviceStatus.stage: what the scheduler runs. STAGE_SEQUENCE is a service
 * sequence, see service_sequence.h. */
typedef enum { STAGE_NORMAL, STAGE_SEQUENCE, STAGE_FACTORY } StartupStage;

/* Why the controller goes to sleep, as begin_sleep() is told. */
typedef enum { SLEEP_IDLE, SLEEP_USER, SLEEP_BATTERY, SLEEP_LINK, SLEEP_UNPLUGGED } SleepReason;

/* What is kept across sleep for the next start, see storage/sleep.h. */
typedef enum { SAVED_IDLE = 1, SAVED_WAKE, SAVED_UNPLUGGED, SAVED_RESUME, SAVED_QUICK } SavedSleep;

/* What a reset request names. A value below SLOT_COUNT is one profile slot. */
typedef enum {
    RESET_GLOBAL = 0x80,          /* the global settings alone */
    RESET_WITH_PAIRING = 0xfd,    /* settings, every profile, the mode and the pairings */
    RESET_PROFILES = 0xfe,        /* settings and the profiles */
    RESET_WITH_CALIBRATION = 0xff /* settings, profiles, the mode and the calibration */
} ResetMask;

/* Profile slots the user can select. */
enum { SLOT_COUNT = 4 };

#endif
