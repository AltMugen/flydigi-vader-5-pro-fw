#include "inputs.h"
#include "battery.h"
#include "debounce.h"
#include <string.h>

enum {
    OVERRIDE_BUTTONS = 1,
    OVERRIDE_MODE = 2,
    OVERRIDE_PRESENT = 4,
    OVERRIDE_AXES = 8,
    OVERRIDE_COMPANION = 16
};

/* Where each part sits in the override payload. A part is taken only when
 * its flag is set and the payload reaches the end of it. */
enum {
    AT_BUTTONS = 0,
    AT_MODE = 4,
    AT_PRESENT = 5,
    AT_AXES = 6,
    AT_COMPANION_VALID = 18,
    AT_COMPANION_LINK = 19,
    AT_COMPANION_POWER = 20,
    AT_COMPANION_ACTIVE = 21,
    OVERRIDE_SIZE = 22
};

_Static_assert(AT_AXES + sizeof(RawAxes) == AT_COMPANION_VALID,
               "the axes fill the payload up to the companion state");

/* Scans without a companion packet that still report its last buttons. */
enum { COMPANION_HOLD_SCANS = 5 };

/* The lines of ButtonPins that the scan reads. */
enum { LEVEL_HOME = 0, LEVEL_PRESENT = 3 };

static struct {
    uint8_t flags;
    uint8_t buttons[4];
    uint8_t mode, present;
    RawAxes axes;
    uint8_t valid, link, power, active;
} overrides;

static struct {
    uint8_t buttons[4];
    uint8_t valid, missed;
} previous;

static Debounce home;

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
        /* Six 16-bit values in the order and byte order of RawAxes. */
        memcpy(&overrides.axes, values + AT_AXES, sizeof overrides.axes);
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

void controls_init(void)
{
    clear_overrides();
    memset(&previous, 0, sizeof previous);
    debounce_init(&home);
}

static inline void apply_overrides(Inputs *inputs)
{
    if (!overrides.flags)
        return;
    if (overrides.flags & OVERRIDE_AXES)
        inputs->axes = overrides.axes;
    if (overrides.flags & OVERRIDE_MODE)
        inputs->switches.mode = overrides.mode;
    if (overrides.flags & OVERRIDE_PRESENT)
        inputs->switches.present = overrides.present;
    if (overrides.flags & OVERRIDE_COMPANION) {
        inputs->companion.valid = overrides.valid != 0;
        inputs->companion.link = overrides.link;
        inputs->companion.power = overrides.power;
        inputs->companion.active = overrides.active;
    }
    if (overrides.flags & OVERRIDE_BUTTONS) {
        for (unsigned i = 0; i < 4; ++i)
            inputs->companion.buttons[i] = overrides.buttons[i];
        memcpy(inputs->controls.buttons.bytes, inputs->companion.buttons, 4);
    }
}

static inline void sample_buttons(Inputs *inputs)
{
    if (inputs->companion.valid) {
        memcpy(previous.buttons, inputs->companion.buttons, 4);
        previous.valid = 1;
        previous.missed = 0;
        memcpy(inputs->controls.buttons.bytes, inputs->companion.buttons, 4);
        return;
    }
    if (previous.valid && previous.missed < COMPANION_HOLD_SCANS) {
        ++previous.missed;
        memcpy(inputs->controls.buttons.bytes, previous.buttons, 4);
        return;
    }
    memset(inputs->controls.buttons.bytes, 0, 4);
    previous.valid = 0;
}

void controls_sample(Inputs *inputs)
{
    RawAxes axes;
    read_axes(&axes);
    inputs->axes = axes;
    ButtonPins pins;
    read_buttons(&pins);
    uint8_t pressed = debounce(&home, pins.level[LEVEL_HOME] != 0);
    if (pressed == UINT8_MAX)
        pressed = 0;
    inputs->switches.present = pins.level[LEVEL_PRESENT] != 0;
    inputs->switches.mode = read_mode_switch();

    /* Hold the last companion packet through the scans that miss one. */
    sample_buttons(inputs);
    inputs->controls.buttons.home = pressed;
    inputs->controls.buttons_valid = 1;
    apply_overrides(inputs);
}

uint16_t battery_read_mv(void)
{
    return read_battery();
}
