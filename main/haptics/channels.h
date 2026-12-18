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
    uint16_t lock_ms, silence_ms;
    uint8_t paused;
    uint32_t pause_start;
} HapticEngine;

extern HapticEngine engine;

extern HapticProfile overrides;
extern uint8_t custom_trigger[2], custom_grip[2];
extern uint8_t grip_stream;

void load_grip(uint8_t side, const HapticProfile *profile);
void load_trigger(uint8_t side, const HapticProfile *profile);

#endif
