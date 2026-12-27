#include "base/frame.h"
#include "system/settings.h"

static inline void layout_input(void)
{
    /* The frame of one pass, which the tests fill and read around the
     * functions that take it, as the scheduler does. What input/ keeps from
     * one pass to the next is not here: tests/native/test_sticks.c and
     * test_scan.c set that up in C. */
    SIZE(Inputs);
    OFFSET(Inputs, controls);
    OFFSET(Inputs, controls.buttons);
    OFFSET(Inputs, controls.buttons.bytes[3]);
    OFFSET(Inputs, controls.buttons_valid);
    OFFSET(Inputs, controls.axes_valid);
    OFFSET(Inputs, controls.rt);
    OFFSET(Inputs, controls.lt_analog);
    OFFSET(Inputs, controls.rt_analog);
    OFFSET(Inputs, changed);
    OFFSET(Inputs, controls.sticks);
    OFFSET(Inputs, raw.axes);
    OFFSET(Inputs, raw.axes_valid);
    OFFSET(Inputs, raw.gyro);
    OFFSET(Inputs, switches);

    /* The settings that the shortcuts read, from a stub of settings(). */
    OFFSET(Settings, global.local_mapping);
    OFFSET(Settings, global.quick_switch);
    OFFSET(Settings, global.sleep_minutes);
    OFFSET(Settings, slot);
}
