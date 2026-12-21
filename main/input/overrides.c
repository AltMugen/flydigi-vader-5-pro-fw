#include "input/overrides.h"
#include "base/bytes.h"
#include <stdbool.h>
#include <string.h>

enum {
    OVERRIDE_BUTTONS = 1,
    OVERRIDE_MODE = 2,
    OVERRIDE_PRESENT = 4,
    OVERRIDE_AXES = 8,
    OVERRIDE_COMPANION = 16
};

/* Where each part sits in the override payload. A part is taken only when
 * its flag is set and the payload reaches the end of it. The axes are six
 * little-endian 16-bit values: lx, ly, rx, ry, lt, rt. */
enum {
    AT_BUTTONS = 0,
    AT_MODE = 4,
    AT_PRESENT = 5,
    AT_AXES = 6,
    AT_COMPANION_VALID = AT_AXES + 6 * 2,
    AT_COMPANION_LINK = 19,
    AT_COMPANION_POWER = 20,
    AT_COMPANION_ACTIVE = 21,
    OVERRIDE_SIZE = 22
};

static struct {
    uint8_t flags;
    uint8_t buttons[4];
    uint8_t mode;
    bool present;
    RawAxes axes;
    uint8_t valid, link, power, active;
} overrides;

void clear_overrides(void)
{
    memset(&overrides, 0, sizeof overrides);
}

void override_controls(uint8_t flags, const uint8_t *values, uint8_t size)
{
    clear_overrides();
    overrides.flags = flags;
    if (!values)
        return;
    uint8_t mode = flags & OVERRIDE_MODE;
    if (flags & OVERRIDE_BUTTONS) {
        if (size < AT_MODE)
            return;
        memcpy(overrides.buttons, values + AT_BUTTONS, sizeof overrides.buttons);
    }
    if (mode) {
        if (size < AT_PRESENT)
            return;
        overrides.mode = values[AT_MODE];
    }
    if (flags & OVERRIDE_PRESENT) {
        if (size < AT_AXES)
            return;
        overrides.present = values[AT_PRESENT] != 0;
    }
    if (flags & OVERRIDE_AXES) {
        if (size < AT_COMPANION_VALID)
            return;
        const uint8_t *axes = values + AT_AXES;
        overrides.axes = (RawAxes){get_le16(axes),     get_le16(axes + 2), get_le16(axes + 4),
                                   get_le16(axes + 6), get_le16(axes + 8), get_le16(axes + 10)};
    }
    if (flags & OVERRIDE_COMPANION) {
        if (size < OVERRIDE_SIZE)
            return;
        overrides.valid = values[AT_COMPANION_VALID];
        overrides.link = values[AT_COMPANION_LINK];
        overrides.power = values[AT_COMPANION_POWER];
        overrides.active = values[AT_COMPANION_ACTIVE];
    }
}

void overrides_apply(RawAxes *axes, Switches *switches, CompanionInput *companion,
                     Controls *controls)
{
    if (!overrides.flags)
        return;
    if (overrides.flags & OVERRIDE_AXES)
        *axes = overrides.axes;
    if (overrides.flags & OVERRIDE_MODE)
        switches->mode = overrides.mode;
    if (overrides.flags & OVERRIDE_PRESENT)
        switches->present = overrides.present;
    if (overrides.flags & OVERRIDE_COMPANION) {
        companion->valid = overrides.valid != 0;
        companion->link = overrides.link;
        companion->power = overrides.power;
        companion->active = overrides.active;
    }
    if (overrides.flags & OVERRIDE_BUTTONS) {
        memcpy(companion->buttons, overrides.buttons, sizeof companion->buttons);
        memcpy(controls->buttons.bytes, overrides.buttons, sizeof controls->buttons.bytes);
    }
}
