#include "haptics/source_policy.h"

static HapticSourcePolicy current;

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
