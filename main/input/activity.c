#include "input/activity.h"
#include "base/ram_code.h"
#include "base/side.h"
#include <stdint.h>

/* A stick held further out than this, three quarters of full scale, is in
 * use. Closer in it may only rest against something. */
enum { ACTIVE_DEFLECTION = 24576 };

/* The buttons of the previous sample, to tell activity by a change, and
 * whether there was a previous sample. Only activity_detect() changes them. */
static struct {
    uint32_t previous_buttons;
    bool buttons_seen;
} activity;

void activity_init(void)
{
    activity.buttons_seen = false;
}

/* Unsigned, so that INT16_MIN has a distance too. */
static inline uint16_t axis_distance(int16_t value)
{
    uint16_t magnitude = value;
    if (value < 0)
        magnitude = -magnitude;
    return magnitude;
}

RAM_CODE bool activity_detect(const Controls *controls)
{
    if (controls->buttons_valid) {
        uint32_t buttons = controls->buttons.mask;
        if (!activity.buttons_seen || buttons != activity.previous_buttons) {
            activity.previous_buttons = buttons;
            activity.buttons_seen = true;
            return true;
        }
    }
    if (controls->axes_valid) {
        for (unsigned i = 0; i < STICK_AXES; ++i) {
            if (axis_distance(controls->sticks[i]) > ACTIVE_DEFLECTION)
                return true;
        }
    }
    return false;
}
