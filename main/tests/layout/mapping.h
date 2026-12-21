#include "base/frame.h"

static inline void layout_mapping(void)
{
    /* The controller's state that a whole profile is run on. The scheduler
     * hands it to mapping_update(), and these are its groups. */
    SIZE(Controls);
    OFFSET(Controls, keyboard);
    OFFSET(Controls, mapped);
    OFFSET(Controls, sticks);
    /* The feedback the engine leaves, which test_haptics.py plays. */
    OFFSET(Inputs, feedback);
}
