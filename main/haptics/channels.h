#ifndef MAIN_HAPTICS_CHANNELS_H
#define MAIN_HAPTICS_CHANNELS_H

#include "motor.h"
#include "haptics/profile.h"
#include <stdbool.h>

enum GripMode { GRIP_OFF, GRIP_WAVE, GRIP_STREAM };

enum TriggerMode {
    TRIGGER_OFF,
    TRIGGER_PROGRAM,
    TRIGGER_WAVE,
    TRIGGER_STREAM,
    TRIGGER_EFFECT,
};

enum { GRIP_MODES = GRIP_STREAM + 1, TRIGGER_MODES = TRIGGER_EFFECT + 1 };

typedef struct {
    uint8_t mode;
    union {
        TriggerProgram program;
        uint8_t parameters[4];
        struct {
            uint8_t start, gain, threshold, flags;
        };
    };
} TriggerChannel;

typedef struct {
    uint8_t mode, gain, flags;
} GripChannel;

typedef struct {
    TriggerChannel trigger[2];
    GripChannel grip[2];
    uint8_t left, right;
    uint16_t remaining, long_delay, short_delay;
    bool playing;
    uint16_t on, off;
    uint8_t pulse_left, pulse_right, repeat, count;
    bool high;
    uint16_t phase_ms;
    uint8_t locked;
    /* Kept from the factory image, unused: both are only ever cleared. */
    uint16_t lock_ms, silence_ms;
    /* Kept from the factory image, unused: nothing in the firmware sets paused,
     * so the 250 ms hold-off it starts from pause_start never runs. */
    uint8_t paused;
    uint32_t pause_start;
} HapticEngine;

extern HapticEngine engine;

extern HapticProfile overrides;
extern uint8_t custom_trigger[2], custom_grip[2];
/* Kept from the factory image, unused: always 0, so the grips never take
 * GRIP_STREAM and the branches that read it do not run. */
extern uint8_t grip_stream;

/* A command's channel byte taken apart. */
typedef struct {
    bool grip;        /* the grip motors, otherwise the triggers */
    uint8_t sides[2]; /* HAPTIC_LEFT, HAPTIC_RIGHT, or both in that order */
    uint8_t count;    /* how many of sides are meant */
} Target;

/* False when the byte names no channel. The target is filled in either way:
 * an unknown group reads as the triggers and an unknown side as both, which
 * is what a profile edit has always taken such a byte to mean. */
bool parse_channel(uint8_t channel, Target *target);

/* HAPTIC_BAD_MODE when the group has no such mode, HAPTIC_TOO_SHORT when the
 * mode reads more parameter bytes than length. */
int check_parameters(bool grip, uint8_t mode, uint8_t length);

void load_grip(uint8_t side, const HapticProfile *profile);
void load_trigger(uint8_t side, const HapticProfile *profile);

#endif
