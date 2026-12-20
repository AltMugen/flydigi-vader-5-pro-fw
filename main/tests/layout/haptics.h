#include "haptics/channels.h"
#include "haptics/haptics.h"
#include "haptics/notify.h"

static inline void layout_haptics(void)
{
    OFFSET(ChannelState, custom_grip);
    OFFSET(ChannelState, custom_trigger);
    OFFSET(ChannelState, grip);
    OFFSET(ChannelState, overrides);
    OFFSET(ChannelState, trigger);
    SIZE(GripChannel);
    SIZE(GripEffect);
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
