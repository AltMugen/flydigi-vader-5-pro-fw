#ifndef MAIN_HAPTICS_NOTIFY_H
#define MAIN_HAPTICS_NOTIFY_H

#include "haptics/profile.h"
#include <stdbool.h>
#include <stdint.h>

/* The controller's own pulses on the grip motors: the cue for a mode change,
 * the preview of a grip edit, the pulse train a mapping asks for. They take
 * the grips from the host's rumble while they play. */

/* Pulse.type. Only PULSE_CUSTOM reads the other fields. */
typedef enum {
    PULSE_CUSTOM, /* the strengths, times and repeat count given */
    PULSE_CANCEL, /* stops the pulse that is playing */
    PULSE_LONG,
    PULSE_SHORT
} PulseType;

/* The levels of the two grips for on_ms, and silence for off_ms between two
 * of them. */
typedef struct {
    uint8_t type; /* a PulseType */
    uint8_t left, right;
    uint16_t on_ms, off_ms;
    uint8_t repeat; /* how many pulses; 0 goes on until a cancel */
} Pulse;

/* The levels on the grips now and how long they stay. Every pulse ends up
 * here; notify_tick() counts it down and silences the grips at 0. */
typedef struct {
    uint8_t left, right;
    uint16_t remaining_ms;
} OneShot;

/* A PULSE_CUSTOM train: the levels for on_ms, silence for off_ms, repeat
 * times over, or until it is cancelled when repeat is 0. */
typedef struct {
    bool playing;
    uint16_t on_ms, off_ms;
    uint8_t left, right, repeat;
    uint8_t count;     /* pulses finished */
    bool high;         /* in the on phase */
    uint16_t phase_ms; /* what is left of the phase */
} Repeat;

typedef struct {
    /* Requests. request_pulse() and request_haptics_reload() write them from wherever
     * they are called, notify_take_requests() takes them on the next pass. */
    volatile Pulse request;
    volatile bool pending;
    volatile HapticReload group;
    volatile bool refresh;

    OneShot shot;
    Repeat train;
    /* Milliseconds until the second burst of the long and of the short
     * notification, 0 when none is due. */
    uint16_t long_delay_ms, short_delay_ms;
    /* A notification is playing: no train may start and the host's rumble
     * waits. Set when one starts, cleared when its last burst ends. */
    bool locked;
    /* Kept from the factory image, unused: both are only ever cleared. */
    uint16_t lock_ms, silence_ms;
} NotifyState;

/* Asks for a pulse. The latest request before a pass wins. */
void request_pulse(Pulse pulse);
/* Asks for the channels of a group to be loaded from the profile again. */
void request_haptics_reload(HapticReload group);
/* Carries out what was asked for since the last pass. */
void notify_take_requests(void);

/* Stops every pulse at once and silences the grips. */
void notify_cancel(void);
/* True while a PULSE_LONG or a PULSE_SHORT plays. */
bool notify_locked(void);
/* Puts the levels on the grips for some milliseconds. */
void notify_play(uint8_t left, uint8_t right, uint16_t duration);
/* One millisecond of every pulse that is playing. */
void notify_tick(void);

#endif
