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

static struct {
    uint8_t flags;
    uint8_t buttons[4];
    uint8_t mode, present;
    RawAxes axes;
    uint8_t valid, link, power, charging;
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
        if (size < 4)
            return;
        memcpy(overrides.buttons, values, 4);
    }
    if (mode) {
        if (size < 5)
            return;
        overrides.mode = values[4];
    }
    if (flags & OVERRIDE_PRESENT) {
        if (size < 6)
            return;
        overrides.present = values[5] != 0;
    }
    if (flags & OVERRIDE_AXES) {
        if (size < 18)
            return;
        memcpy(&overrides.axes.lx, values + 6, 2);
        memcpy(&overrides.axes.ly, values + 8, 2);
        memcpy(&overrides.axes.rx, values + 10, 2);
        memcpy(&overrides.axes.ry, values + 12, 2);
        memcpy(&overrides.axes.lt, values + 14, 2);
        memcpy(&overrides.axes.rt, values + 16, 2);
    }
    if (flags & OVERRIDE_COMPANION) {
        if (size < 22)
            return;
        overrides.valid = values[18];
        overrides.link = values[19];
        overrides.power = values[20];
        overrides.charging = values[21];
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
    if (overrides.flags & OVERRIDE_AXES) {
        inputs->axes.lx = overrides.axes.lx;
        inputs->axes.ly = overrides.axes.ly;
        inputs->axes.rx = overrides.axes.rx;
        inputs->axes.ry = overrides.axes.ry;
        inputs->axes.lt = overrides.axes.lt;
        inputs->axes.rt = overrides.axes.rt;
    }
    if (overrides.flags & OVERRIDE_MODE)
        inputs->switches.mode = overrides.mode;
    if (overrides.flags & OVERRIDE_PRESENT)
        inputs->switches.present = overrides.present;
    if (overrides.flags & OVERRIDE_COMPANION) {
        inputs->companion.valid = overrides.valid != 0;
        inputs->companion.link = overrides.link;
        inputs->companion.power = overrides.power;
        inputs->companion.charging = overrides.charging;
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
    if (previous.valid && previous.missed < 5) {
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
    inputs->axes.lx = axes.lx;
    inputs->axes.ly = axes.ly;
    inputs->axes.rx = axes.rx;
    inputs->axes.ry = axes.ry;
    inputs->axes.lt = axes.lt;
    inputs->axes.rt = axes.rt;
    ButtonPins pins;
    read_buttons(&pins);
    uint8_t pressed = debounce(&home, pins.level[0] != 0);
    if (pressed == UINT8_MAX)
        pressed = 0;
    inputs->switches.present = pins.level[3] != 0;
    inputs->switches.mode = read_mode_switch();

    /* Hold the last companion packet through five missed scans. */
    sample_buttons(inputs);
    inputs->controls.buttons.home = pressed;
    inputs->controls.buttons_valid = 1;
    apply_overrides(inputs);
}

uint16_t battery_read_mv(void)
{
    return read_battery();
}
