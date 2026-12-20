#include "input/sample.h"
#include "base/sampling.h"
#include "input/debounce.h"
#include "input/overrides.h"
#include <string.h>

/* Scans without a companion packet that still report its last buttons. */
enum { COMPANION_HOLD_SCANS = 5 };

/* The lines of ButtonPins that the scan reads. */
enum { LEVEL_HOME = 0, LEVEL_PRESENT = 3 };

static struct {
    uint8_t buttons[4];
    uint8_t valid, missed;
} previous;

static Debounce home;

void controls_init(void)
{
    clear_overrides();
    memset(&previous, 0, sizeof previous);
    debounce_init(&home);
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
    overrides_apply(inputs);
}
