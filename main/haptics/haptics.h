#ifndef MAIN_HAPTICS_HAPTICS_H
#define MAIN_HAPTICS_HAPTICS_H

#include "base/frame.h"
#include <stdbool.h>

/* The motors' entry points for the app: start-up and one pass of the main
 * loop. The rest of what the app calls is in notify.h for the grip pulses,
 * commands.h for the host's motor commands, stats.h for the counters and
 * motor_test.h for the factory test. profile.h is the stored record. */

/* The channels that reload_effects() and refresh_haptics() load again. */
enum { UPDATE_TRIGGERS = 1, UPDATE_GRIPS = 2, UPDATE_ALL = 0xff };

/* haptics_update()'s own state. */
typedef struct {
    uint32_t report_ms; /* ms since the motor statistics were last traced */
    /* Kept from the factory image, unused: nothing in the firmware sets paused,
     * so the 250 ms hold-off it starts from pause_start never runs. */
    uint8_t paused;
    uint32_t pause_start;
} HapticEngine;

void haptics_init(void);
/* active: a host is using the controller. Without one nothing plays and a
 * pulse that was running or requested is dropped. */
void haptics_update(Inputs *inputs, uint32_t elapsed, bool active);

/* What the motor test drives the motors through. */
void test_grips(uint8_t left, uint8_t right);
void reset_stream_inputs(void);
void test_stream_gains(uint8_t lt, uint8_t rt, uint8_t left, uint8_t right);
void stop_test_motors(void);

void reload_effects(uint8_t group);

#endif
