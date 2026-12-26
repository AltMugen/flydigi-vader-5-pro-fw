#ifndef MAIN_HAPTIC_SOURCE_H
#define MAIN_HAPTIC_SOURCE_H
#include <stdbool.h>

typedef enum {
    HAPTIC_SOURCE_AUTO = 0,
    HAPTIC_SOURCE_GAME = 1,
    HAPTIC_SOURCE_LINKED = 2,
    HAPTIC_SOURCE_OFF = 3
} HapticSourcePolicy;

typedef enum { TRIGGER_SOURCE_SILENT, TRIGGER_SOURCE_MIRROR, TRIGGER_SOURCE_DIRECT } TriggerSource;

/* Source choice affects only WAVE. OFF is a separate hard motor mute. */

static inline TriggerSource trigger_source(HapticSourcePolicy policy, bool v2)
{
    switch (policy) {
        case HAPTIC_SOURCE_AUTO:
            return v2 ? TRIGGER_SOURCE_DIRECT : TRIGGER_SOURCE_MIRROR;
        case HAPTIC_SOURCE_GAME:
            return v2 ? TRIGGER_SOURCE_DIRECT : TRIGGER_SOURCE_SILENT;
        case HAPTIC_SOURCE_LINKED:
            return TRIGGER_SOURCE_MIRROR;
        case HAPTIC_SOURCE_OFF:
        default:
            return TRIGGER_SOURCE_SILENT;
    }
}

#endif
