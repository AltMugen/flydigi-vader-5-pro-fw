#include "haptics/channels.h"

static inline void layout_haptics(void)
{
    SIZE(TriggerChannel);
    OFFSET(HapticEngine, grip);
    OFFSET(HapticEngine, left);
    OFFSET(HapticEngine, paused);
    OFFSET(HapticEngine, pause_start);
}
