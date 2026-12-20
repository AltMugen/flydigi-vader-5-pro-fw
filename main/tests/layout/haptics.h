#include "haptics/channels.h"
#include "haptics/notify.h"

static inline void layout_haptics(void)
{
    SIZE(GripEffect);
    OFFSET(HapticEngine, grip);
    OFFSET(HapticEngine, paused);
    OFFSET(HapticEngine, pause_start);
    OFFSET(HapticProfile, grips);
    OFFSET(HapticProfile, presets);
    OFFSET(HapticProfile, triggers);
    OFFSET(NotifyState, shot);
    SIZE(TriggerChannel);
    SIZE(TriggerEffect);
    SIZE(TriggerPreset);
}
