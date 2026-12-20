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

/* HapticProfile.version of a record this firmware accepts. */
enum { HAPTIC_PROFILE_VERSION = 2 };

typedef struct {
    uint8_t version; /* HAPTIC_PROFILE_VERSION */
    TriggerEffect triggers[2];
    GripEffect grips[2];
    TriggerPreset presets[2];
    uint8_t reserved;
} HapticProfile;

_Static_assert(sizeof(HapticProfile) == 32, "haptic profile size");

/* The channels to load from the profile again. */
typedef enum { RELOAD_TRIGGERS = 1, RELOAD_GRIPS = 2, RELOAD_ALL = 0xff } HapticReload;

#endif
