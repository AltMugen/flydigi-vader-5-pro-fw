#include "haptics/profile.h"

static inline void layout_haptics(void)
{
    /* The dev_aud_N record in flash. */
    OFFSET(HapticProfile, grips);
    OFFSET(HapticProfile, presets);
    OFFSET(HapticProfile, triggers);
    SIZE(GripEffect);
    SIZE(TriggerEffect);
    SIZE(TriggerPreset);
}
