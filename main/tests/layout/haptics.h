#include "haptics/channels.h"

static inline void layout_haptics(void)
{
    SIZE(GripEffect);
    OFFSET(HapticEngine, grip);
    OFFSET(HapticEngine, left);
    OFFSET(HapticEngine, paused);
    OFFSET(HapticEngine, pause_start);
    OFFSET(HapticProfile, grips);
    OFFSET(HapticProfile, presets);
    OFFSET(HapticProfile, triggers);
    SIZE(TriggerChannel);
    SIZE(TriggerEffect);
    SIZE(TriggerPreset);
}
