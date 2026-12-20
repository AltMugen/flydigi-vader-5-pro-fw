#ifndef MAIN_HAPTICS_HAPTICS_H
#define MAIN_HAPTICS_HAPTICS_H

#include "haptics/profile.h"
#include "base/frame.h"
#include <stdbool.h>

/* The motors' entry points for the app: start-up and one pass of the main
 * loop. The rest of what the app calls is in notify.h for the grip pulses,
 * commands.h for the host's motor commands, stats.h for the counters and
 * motor_test.h for the factory test. profile.h is the stored record. */

/* haptics_update()'s own state. */
typedef struct {
    uint32_t report_ms; /* ms since the motor statistics were last traced */
    /* Kept from the factory image, unused: nothing in the firmware sets paused,
     * so the 250 ms hold-off it starts from pause_start never runs. */
    uint8_t paused;
    uint32_t pause_start;
} HapticEngine;

void haptics_init(void);
/* One pass: plays what the mapping left in controls->mapped, the rumble only
 * while feedback->active. A trigger that plays a program is then reported to
 * the host as player_latch() has it.
 * active: a host is using the controller. Without one nothing plays and a
 * pulse that was running or requested is dropped. */
void haptics_update(Controls *controls, const Feedback *feedback, uint32_t elapsed, bool active);

/* Loads the channels from the profile. A reload of the grips alone also plays
 * their new levels for a moment; a group that is none of the three does
 * nothing. Only notify.c calls it, for request_haptics_reload(). */
void haptics_reload(HapticReload group);

#endif
