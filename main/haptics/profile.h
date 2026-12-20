#ifndef MAIN_HAPTIC_PROFILE_H
#define MAIN_HAPTIC_PROFILE_H

#include <stdint.h>

/* Each dev_aud_N record describes both sides of the controller. */
typedef struct {
    uint8_t mode, parameters[10]; /* a TriggerMode */
} TriggerEffect;

typedef struct {
    uint8_t mode, level; /* a GripMode */
} GripEffect;

typedef struct {
    uint8_t type, reserved;
} TriggerPreset;

typedef struct {
    uint8_t version;
    TriggerEffect triggers[2];
    GripEffect grips[2];
    TriggerPreset presets[2];
    uint8_t reserved;
} HapticProfile;

_Static_assert(sizeof(HapticProfile) == 32, "haptic profile size");

/* The overrides a host has set, in the shape of a profile. channels.c
 * defines it; system/ reads it through this header. */
const HapticProfile *haptic_overrides(void);
/* Provided by the app, and called only there. */
void set_trigger_type(uint8_t side, uint8_t type);

/* system/ and protocol/ still take the port through this header. */
#include "haptics/required.h"

#endif
