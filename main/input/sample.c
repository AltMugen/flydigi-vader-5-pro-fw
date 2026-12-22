#include "input/sample.h"
#include "base/ram_code.h"
#include "base/sampling.h"
#include "input/debounce.h"
#include "input/overrides.h"
#include <stdbool.h>
#include <string.h>

/* Scans without a companion packet that still report its last buttons. */
enum { COMPANION_HOLD_SCANS = 5 };

/* The lines of ButtonPins that the scan reads. */
enum { LEVEL_HOME = 0, LEVEL_PRESENT = 3 };

/* Only controls_sample() changes these. buttons is the companion's last
 * packet, valid says there is one, and missed counts the scans since it
 * came. home debounces the one button the main board reads itself. */
static struct {
    uint8_t buttons[4];
    bool valid;
    uint8_t missed;
    Debounce home;
} scan;

void controls_init(void)
{
    clear_overrides();
    memset(&scan, 0, sizeof scan);
    debounce_init(&scan.home);
}

static inline void sample_buttons(const CompanionInput *companion, Buttons *buttons)
{
    if (companion->valid) {
        memcpy(scan.buttons, companion->buttons, 4);
        scan.valid = true;
        scan.missed = 0;
        memcpy(buttons->bytes, companion->buttons, 4);
        return;
    }
    if (scan.valid && scan.missed < COMPANION_HOLD_SCANS) {
        ++scan.missed;
        memcpy(buttons->bytes, scan.buttons, 4);
        return;
    }
    memset(buttons->bytes, 0, 4);
    scan.valid = false;
}

RAM_CODE void controls_sample(RawAxes *axes, Switches *switches, CompanionInput *companion,
                              Controls *controls)
{
    read_axes(axes);
    ButtonPins pins;
    read_buttons(&pins);
    uint8_t pressed = debounce(&scan.home, pins.level[LEVEL_HOME] != 0);
    if (pressed == UINT8_MAX)
        pressed = 0;
    switches->present = pins.level[LEVEL_PRESENT] != 0;
    switches->mode = read_mode_switch();

    /* Hold the last companion packet through the scans that miss one. */
    sample_buttons(companion, &controls->buttons);
    controls->buttons.home = pressed;
    controls->buttons_valid = 1;
    overrides_apply(axes, switches, companion, controls);
}
