#include "haptics/haptics.h"
#include "haptics/profile.h"

static inline void layout_haptics(void)
{
    /* Kept from the factory image: nothing in the firmware sets paused, so the
     * test of haptics_update() writes both to reach the hold-off. */
    OFFSET(HapticEngine, paused);
    OFFSET(HapticEngine, pause_start);
    /* The dev_aud_N record in flash. */
    OFFSET(HapticProfile, grips);
    OFFSET(HapticProfile, presets);
    OFFSET(HapticProfile, triggers);
    SIZE(GripEffect);
    SIZE(TriggerEffect);
    SIZE(TriggerPreset);
}
