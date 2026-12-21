/* Chord and remapping detection, built for and run on the build machine. */
#include "base/buttons.h"
#include "input/shortcuts.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static ShortcutEvent chords[8];
static RemapEvent remaps[8];
static unsigned chord_count, remap_count;

static void on_shortcut(const ShortcutEvent *event)
{
    assert(chord_count < 8);
    chords[chord_count++] = *event;
}

static void on_remap(const RemapEvent *event)
{
    assert(remap_count < 8);
    remaps[remap_count++] = *event;
}

static const ShortcutHandlers handlers = {on_shortcut, on_remap};
static bool local_mapping;

static void step(uint32_t buttons, uint32_t ms)
{
    Controls controls;
    memset(&controls, 0, sizeof controls);
    controls.buttons.mask = buttons;
    controls.buttons_valid = 1;
    controls.axes_valid = 1;
    shortcuts_update(ms, &controls, local_mapping, &handlers);
}

static void reset(void)
{
    /* A pass without a sample of the buttons lets go of everything. */
    static const Controls no_sample;
    shortcuts_update(1, &no_sample, false, &handlers);
    chord_count = remap_count = 0;
}

#define BIT(button) (1u << (button))

int main(void)
{
    shortcuts_init();

    /* A tap fires on release, with the row's action and argument. */
    reset();
    step(BIT(GP_MENU) | BIT(GP_B), 100);
    assert(chord_count == 0);
    step(0, 1);
    assert(chord_count == 1 && chords[0].action == SHORTCUT_SLOT && chords[0].argument == 1);
    assert(chords[0].trigger == TRIGGER_TAP);

    /* Held past 400 ms it is no longer a tap. */
    reset();
    step(BIT(GP_MENU) | BIT(GP_B), 400);
    step(0, 1);
    assert(chord_count == 0);

    /* A hold fires once when its time is reached, not again and not on release. */
    reset();
    uint32_t power_off = BIT(GP_LB) | BIT(GP_RB) | BIT(GP_START);
    step(power_off, 2999);
    assert(chord_count == 0);
    step(power_off, 1);
    step(power_off, 5000);
    step(0, 1);
    assert(chord_count == 1 && chords[0].action == SHORTCUT_POWER_OFF);
    assert(chords[0].trigger == TRIGGER_HOLD);

    /* Home alone passes two hold thresholds. */
    reset();
    step(BIT(GP_HOME), 2000);
    step(BIT(GP_HOME), 3000);
    assert(chord_count == 2 && chords[0].action == SHORTCUT_HOME_LONG);
    assert(chords[1].action == SHORTCUT_HOME_SLEEP);

    /* Letting go of one button of a larger chord does not tap the smaller one. */
    reset();
    step(BIT(GP_MENU) | BIT(GP_HOME), 10);
    step(BIT(GP_HOME), 10);
    step(0, 1);
    assert(chord_count == 1 && chords[0].action == SHORTCUT_MENU_HOME);

    /* Mode with an extra button and a key, held for 1.5 s, binds the two. Key
     * numbers are the local mapping's: C is 14 and A is 10. */
    reset();
    local_mapping = true;
    uint32_t gesture = BIT(GP_MODE) | BIT(GP_C) | BIT(GP_A);
    step(gesture, 1499);
    assert(remap_count == 1 && remaps[0].kind == REMAP_HOLD);
    step(gesture, 1);
    step(gesture, 1500);
    assert(remap_count == 2 && remaps[1].kind == REMAP_BUTTON);
    assert(remaps[1].from == 14 && remaps[1].to == shortcut_button(GP_A));
    assert(chord_count == 0);

    /* With local mapping off the gesture is only noted, once. */
    reset();
    local_mapping = false;
    step(gesture, 1500);
    step(gesture, 1500);
    assert(remap_count == 1 && remaps[0].kind == REMAP_IGNORED && remaps[0].from == 14);

    /* shortcuts_init() forgets a gesture: neither the time it was held nor the
     * extra button picked for it is left. */
    reset();
    local_mapping = true;
    step(gesture, 1499);
    shortcuts_init();
    step(gesture, 1499);
    assert(remap_count == 2 && remaps[1].kind == REMAP_HOLD);
    step(gesture, 1);
    assert(remap_count == 3 && remaps[2].kind == REMAP_BUTTON);
    for (unsigned init = 0; init < 2; ++init) {
        reset();
        step(0, 1); /* only released buttons end a gesture */
        step(BIT(GP_MODE) | BIT(GP_C), 100);
        assert(remap_count == 1 && remaps[0].kind == REMAP_CANDIDATE);
        if (init)
            shortcuts_init();
        step(BIT(GP_MODE) | BIT(GP_A), 1500);
        assert(remap_count == (init ? 1 : 3));
    }
    /* So is a hold of the extra button alone, with the direction it had. */
    reset();
    step(0, 1);
    step(BIT(GP_MODE) | BIT(GP_C), 1499);
    shortcuts_init();
    step(BIT(GP_MODE) | BIT(GP_C), 1499);
    assert(remap_count == 2 && remaps[1].kind == REMAP_CANDIDATE);
    step(BIT(GP_MODE) | BIT(GP_C), 1);
    assert(remap_count == 3 && remaps[2].kind == REMAP_BUTTON && remaps[2].to == 14);

    puts("Chord taps, holds, overlaps and local remapping passed");
    return 0;
}
