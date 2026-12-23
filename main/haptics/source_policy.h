#ifndef MAIN_HAPTIC_SOURCE_POLICY_H
#define MAIN_HAPTIC_SOURCE_POLICY_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    HAPTIC_SOURCE_AUTO = 0,
    HAPTIC_SOURCE_GAME = 1,
    HAPTIC_SOURCE_LINKED = 2,
    HAPTIC_SOURCE_OFF = 3
} HapticSourcePolicy;

typedef enum { TRIGGER_SOURCE_SILENT, TRIGGER_SOURCE_MIRROR, TRIGGER_SOURCE_DIRECT } TriggerSource;

/* Source choice affects only WAVE. OFF is a separate hard motor mute. */
TriggerSource trigger_source(HapticSourcePolicy policy, bool v2);
HapticSourcePolicy haptic_source_policy(void);
bool haptic_source_set(HapticSourcePolicy policy);
bool haptic_triggers_off(void);

#endif
