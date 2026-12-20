#ifndef MAIN_HAPTIC_PROFILE_H
#define MAIN_HAPTIC_PROFILE_H

#include <stdint.h>

/* Each dev_aud_N record describes both sides of the controller. */
typedef struct {
    uint8_t mode, parameters[10];
} TriggerEffect;

typedef struct {
    uint8_t mode, level;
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

/* The selected slot's profile, and a request to keep an edited one. The
 * settings manager provides both. */
const HapticProfile *haptic_profile(void);
void save_haptic_profile(const HapticProfile *profile);
const HapticProfile *haptic_overrides(void);
void set_trigger_type(uint8_t side, uint8_t type);
void refresh_haptics(uint8_t group);

#endif
