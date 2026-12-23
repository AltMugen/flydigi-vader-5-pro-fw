#include "haptics/source_policy.h"

static HapticSourcePolicy current;

TriggerSource trigger_source(HapticSourcePolicy policy, bool v2)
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

HapticSourcePolicy haptic_source_policy(void)
{
    return current;
}

bool haptic_source_set(HapticSourcePolicy policy)
{
    if ((unsigned)policy > HAPTIC_SOURCE_OFF)
        return false;
    current = policy;
    return true;
}

bool haptic_triggers_off(void)
{
    return current == HAPTIC_SOURCE_OFF;
}
