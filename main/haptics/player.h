#ifndef MAIN_HAPTICS_PLAYER_H
#define MAIN_HAPTICS_PLAYER_H

#include "base/side.h"
#include <stdbool.h>
#include <stdint.h>

/* The samples a trigger motor takes in a 1 ms step. */
enum { STEP_SAMPLES = 2 };

/* What a trigger plays in TRIGGER_PROGRAM, in the order a host sends it.
 * press and release are points of the trigger's travel. A sustained program
 * repeats waveform between them, gap ms apart; any other plays waveform once
 * on the way down past press and release_waveform once on the way up past
 * release. The waveforms are indexes into waveforms[], and one that is out of
 * range plays nothing. gain scales the samples, GAIN_UNITY leaving them as
 * they are; start_gain and end_gain scale it again at press and at release.
 * Nothing reads type. */
typedef struct {
    uint8_t type, press, release, sustained, gap;
    uint8_t gain, start_gain, end_gain, waveform, release_waveform;
} TriggerProgram;

_Static_assert(sizeof(TriggerProgram) == 10, "trigger program size");

/* Why player_select() loaded nothing. channels.c passes the number on next to
 * its HapticStatus codes, and the host's trace prints it. */
typedef enum {
    PLAYER_OK = 0,
    PLAYER_BAD_SIDE = -1, /* not HAPTIC_LEFT, HAPTIC_RIGHT or HAPTIC_BOTH */
    PLAYER_BAD_TYPE = -2, /* neither the sustained nor the short table */
    PLAYER_NO_RANGE = -3  /* no range of the table holds the two values */
} PlayerStatus;

/* Both sides stop and forget their programs. */
void player_init(void);
/* The side plays this program from its start. Not for HAPTIC_BOTH. */
void player_load(Side side, const TriggerProgram *program);
/* The side stops and waits for the next crossing; its program stays. */
void player_reset(Side side);
/* TRIGGER_EFFECT: builds a program from the range tables and loads it. type 0
 * is a sustained waveform chosen by x and y, type 1 a short one chosen by x
 * and the press point. side is a Side or HAPTIC_BOTH. */
PlayerStatus player_select(uint8_t side, uint8_t type, uint8_t x, uint8_t y, uint8_t press);
/* What the mapping sees for a trigger that plays a program: 255 from the press
 * point until the trigger is let go past the release point, 0 otherwise. A
 * program without either point leaves value as it is. */
uint8_t player_latch(Side side, uint8_t value);
/* One 1 ms step of both players for the triggers' travel, left and right:
 * STEP_SAMPLES samples for each side. True when a waveform started in this
 * step. */
bool player_render(const uint8_t travel[SIDES], uint8_t out[SIDES][STEP_SAMPLES]);

#endif
