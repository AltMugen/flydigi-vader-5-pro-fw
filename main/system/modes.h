#ifndef MAIN_SYSTEM_MODES_H
#define MAIN_SYSTEM_MODES_H

#include <stdbool.h>
#include <stdint.h>

/* The values the app's modules pass each other: how the controller is
 * connected, whether it is on, what the scheduler runs, why it sleeps. Types
 * and constants only, so that a file with no other tie to system/ can include
 * it. */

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
 * state by hand. While it is set, select_state() picks the boot state unless
 * the controller is in standby, where the sleep, factory and sequence states
 * are picked as with any transport. A link configured while it is set
 * selects OUTPUT_OFF. */
typedef enum { TRANSPORT_CABLE, TRANSPORT_WIRELESS, TRANSPORT_INJECTED } Transport;

/* The state of the link:
 * - LINK_SEARCHING: not connected, looking for the peer. Set by
 *   init_pairing(), when the display board stops reporting a host on its
 *   cable, and when the radio chip reports a receiver that is paired but out
 *   of step (PEER_UNSYNCED) or the display board PAIR_STATE_SEARCHING.
 * - LINK_CONNECTED: connected.
 * - LINK_UNPAIRED: no peer at all: the radio chip has no paired receiver and
 *   is pairing (PEER_UNAVAILABLE), or the display board dropped its peer
 *   (PAIR_STATE_RESET).
 * Leaving LINK_CONNECTED for LINK_SEARCHING silences the outputs, for
 * LINK_UNPAIRED it does not, see link_watch_update(). The values are those
 * of the radio chip's and the board's frames and of the host's commands.
 * The display board and the host may also ask for LINK_LAST. What it means is
 * not known; it is stored like the others and counts as not connected. */
typedef enum { LINK_SEARCHING, LINK_CONNECTED, LINK_UNPAIRED, LINK_LAST } LinkStatus;

static inline bool on_dongle(ConnectionMode mode)
{
    return mode == CONNECTION_DONGLE || mode == CONNECTION_DONGLE_ALIAS;
}

static inline bool on_bluetooth(ConnectionMode mode)
{
    return mode == CONNECTION_BLUETOOTH || mode == CONNECTION_BLUETOOTH_ALIAS;
}

/* DeviceStatus.power: what the state machine is asked for. In standby the
 * controller is off and only charges. Nothing sets DEVICE_RESUMING, and so
 * nothing reaches STATE_READY, which select_state() gives for it. */
typedef enum { DEVICE_ON, DEVICE_STANDBY, DEVICE_RESUMING } PowerState;

/* DeviceStatus.stage: what the scheduler runs. STAGE_SEQUENCE is a service
 * sequence, see service_sequence.h. */
typedef enum { STAGE_NORMAL, STAGE_SEQUENCE, STAGE_FACTORY } StartupStage;

/* What the scheduler runs in a pass. state_select.h says which state the
 * device status asks for, and transitions.h takes the controller there. */
typedef enum {
    STATE_NONE,
    STATE_BOOT,
    STATE_FACTORY,
    STATE_SEQUENCE,
    STATE_SLEEP,
    STATE_READY,
    STATE_RUN,
    /* A dongle mode off the cable. It runs as STATE_RUN does and is a state of
     * its own so that plugging or pulling the cable is a change of state,
     * which sets the link up again or resumes it, see can_resume(). */
    STATE_RUN_WIRELESS,
    STATE_COMPANION,
    STATE_RAW,
    STATE_COUNT
} RunState;

/* Why the controller goes to sleep, as begin_sleep() is told. */
typedef enum { SLEEP_IDLE, SLEEP_USER, SLEEP_BATTERY, SLEEP_LINK, SLEEP_UNPLUGGED } SleepReason;

/* What a reset request names. A value below SLOT_COUNT is one profile slot. The
 * host may send any other byte; it names nothing and is refused when the
 * request is carried out. */
typedef enum {
    RESET_GLOBAL = 0x80,          /* the global settings alone */
    RESET_WITH_PAIRING = 0xfd,    /* settings, every profile, the mode and the pairings */
    RESET_PROFILES = 0xfe,        /* settings and the profiles */
    RESET_WITH_CALIBRATION = 0xff /* settings, profiles, the mode and the calibration */
} ResetMask;

/* Profile slots the user can select. */
enum { SLOT_COUNT = 4 };

#endif
