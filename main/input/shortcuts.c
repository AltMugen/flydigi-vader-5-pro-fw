#include "input/shortcuts.h"
#include <stdbool.h>
#include <string.h>

typedef struct {
    uint8_t buttons[3];
    uint8_t count;
    uint32_t min_ms, max_ms;
    ShortcutTrigger trigger;
    ShortcutAction action;
    uint8_t argument; /* see ShortcutAction */
} Shortcut;

/* Tap actions fire on release. The firmware checks only the upper time limit. */
#define TAP      2, 400, TRIGGER_TAP
#define HOLD(ms) ms, UINT32_MAX, TRIGGER_HOLD

static const Shortcut shortcuts[] = {
    {{GP_SELECT, GP_START, GP_MENU}, 3, HOLD(5000), SHORTCUT_FACTORY_RESET, 0},
    {{GP_MENU, GP_HOME}, 2, HOLD(3000), SHORTCUT_CLEAR_PAIRING, 0},
    {{GP_MENU, GP_DPAD_UP}, 2, HOLD(3000), SHORTCUT_MODE, 0},
    {{GP_MENU, GP_DPAD_LEFT}, 2, HOLD(3000), SHORTCUT_MODE, 1},
    {{GP_MENU, GP_DPAD_RIGHT}, 2, HOLD(3000), SHORTCUT_MODE, 2},
    {{GP_SELECT, GP_START, GP_DPAD_UP}, 3, HOLD(3000), SHORTCUT_CALIBRATE, 0},
    {{GP_SELECT, GP_START, GP_DPAD_UP}, 3, TAP, SHORTCUT_END_CALIBRATION, 0},
    {{GP_LB, GP_START, GP_DPAD_DOWN}, 3, HOLD(3000), SHORTCUT_RADIO_UPDATE, 0},
    {{GP_LB, GP_START, GP_DPAD_RIGHT}, 3, HOLD(3000), SHORTCUT_MAIN_UPDATE, 0},
    {{GP_LB, GP_START, GP_DPAD_LEFT}, 3, HOLD(3000), SHORTCUT_NONE, 0},
    {{GP_LB, GP_RB, GP_START}, 3, HOLD(3000), SHORTCUT_POWER_OFF, 0},
    {{GP_MENU, GP_A}, 2, TAP, SHORTCUT_SLOT, 0},
    {{GP_MENU, GP_B}, 2, TAP, SHORTCUT_SLOT, 1},
    {{GP_MENU, GP_X}, 2, TAP, SHORTCUT_SLOT, 2},
    {{GP_MENU, GP_Y}, 2, TAP, SHORTCUT_SLOT, 3},
    {{GP_MODE, GP_C}, 2, TAP, SHORTCUT_EXTRA_TURBO, GP_C},
    {{GP_MODE, GP_Z}, 2, TAP, SHORTCUT_EXTRA_TURBO, GP_Z},
    {{GP_MODE, GP_M1}, 2, TAP, SHORTCUT_EXTRA_TURBO, GP_M1},
    {{GP_MODE, GP_M2}, 2, TAP, SHORTCUT_EXTRA_TURBO, GP_M2},
    {{GP_MODE, GP_M3}, 2, TAP, SHORTCUT_EXTRA_TURBO, GP_M3},
    {{GP_MODE, GP_M4}, 2, TAP, SHORTCUT_EXTRA_TURBO, GP_M4},
    {{GP_MODE, GP_M5}, 2, TAP, SHORTCUT_EXTRA_TURBO, GP_M5},
    {{GP_MODE, GP_M6}, 2, TAP, SHORTCUT_EXTRA_TURBO, GP_M6},
    {{GP_MODE, GP_DPAD_UP}, 2, TAP, SHORTCUT_TURBO, GP_DPAD_UP},
    {{GP_MODE, GP_DPAD_RIGHT}, 2, TAP, SHORTCUT_TURBO, GP_DPAD_RIGHT},
    {{GP_MODE, GP_DPAD_DOWN}, 2, TAP, SHORTCUT_TURBO, GP_DPAD_DOWN},
    {{GP_MODE, GP_DPAD_LEFT}, 2, TAP, SHORTCUT_TURBO, GP_DPAD_LEFT},
    {{GP_MODE, GP_A}, 2, TAP, SHORTCUT_TURBO, GP_A},
    {{GP_MODE, GP_B}, 2, TAP, SHORTCUT_TURBO, GP_B},
    {{GP_MODE, GP_X}, 2, TAP, SHORTCUT_TURBO, GP_X},
    {{GP_MODE, GP_Y}, 2, TAP, SHORTCUT_TURBO, GP_Y},
    {{GP_MODE, GP_LB}, 2, TAP, SHORTCUT_TURBO, GP_LB},
    {{GP_MODE, GP_RB}, 2, TAP, SHORTCUT_TURBO, GP_RB},
    {{GP_MODE, GP_LT}, 2, TAP, SHORTCUT_TURBO, GP_LT},
    {{GP_MODE, GP_RT}, 2, TAP, SHORTCUT_TURBO, GP_RT},
    {{GP_MODE, GP_THL}, 2, TAP, SHORTCUT_TURBO, GP_THL},
    {{GP_MODE, GP_THR}, 2, TAP, SHORTCUT_TURBO, GP_THR},
    {{GP_HOME}, 1, TAP, SHORTCUT_HOME, 0},
    {{GP_HOME}, 1, HOLD(2000), SHORTCUT_HOME_LONG, 0},
    {{GP_HOME}, 1, HOLD(5000), SHORTCUT_HOME_SLEEP, 0},
    {{GP_MENU, GP_HOME}, 2, TAP, SHORTCUT_MENU_HOME, 0},
};

enum { SHORTCUT_COUNT = sizeof shortcuts / sizeof shortcuts[0] };

typedef struct {
    uint32_t elapsed;
    bool fired, pressed, blocked;
} Press;

static struct {
    Press press[SHORTCUT_COUNT];
    uint32_t masks[SHORTCUT_COUNT];
    uint8_t previous_count;
} combos;

static inline uint32_t shortcut_mask(const Shortcut *key)
{
    uint32_t mask = 0;
    uint8_t j = 0;
    while (j < key->count) {
        uint8_t button = key->buttons[j++];
        if (button < 32)
            mask |= 1u << button;
    }
    return mask;
}

void shortcuts_init(void)
{
    for (int i = 0; i < SHORTCUT_COUNT; ++i) {
        const Shortcut *key = &shortcuts[i];
        combos.masks[i] = shortcut_mask(key);
    }
    remap_init();
}

static inline void run_shortcut(const Shortcut *key, unsigned index, ShortcutSink sink)
{
    ShortcutEvent event = {index, key->trigger, key->action, key->argument};
    sink(&event);
}

/* True once, when the hold reaches the row's time. */
static inline bool hold_elapsed(Press *press, const Shortcut *key, uint32_t elapsed)
{
    press->elapsed += elapsed;
    if (!press->fired && press->elapsed >= key->min_ms) {
        press->fired = true;
        return true;
    }
    return false;
}

static void reset_hold(Press *press)
{
    press->elapsed = 0;
    press->fired = false;
}

static void on_match(Press *press, unsigned i, uint8_t count, uint32_t elapsed, ShortcutSink sink)
{
    const Shortcut *key = &shortcuts[i];
    /* No row has TRIGGER_SIMPLE; its branches here and in on_release() are
     * kept from the factory image, unused. */
    if (key->trigger != TRIGGER_SIMPLE) {
        if (key->trigger == TRIGGER_HOLD) {
            if (hold_elapsed(press, key, elapsed))
                run_shortcut(key, i, sink);
        } else {
            /* Releasing part of a larger chord must not start a tap. */
            if (!press->pressed && combos.previous_count > count)
                press->blocked = true;
            press->elapsed += elapsed;
            if (press->elapsed >= key->max_ms)
                press->fired = true;
        }
    } else if (hold_elapsed(press, key, elapsed)) {
        run_shortcut(key, i, sink);
    }
}

static void on_release(Press *press, const Shortcut *key, unsigned i, uint8_t count,
                       ShortcutSink sink)
{
    if (key->trigger == TRIGGER_SIMPLE || key->trigger == TRIGGER_HOLD) {
        reset_hold(press);
    } else {
        if (press->pressed) {
            if (count > key->count)
                press->blocked = true;
            if (!press->fired && !press->blocked && press->elapsed < key->max_ms)
                run_shortcut(key, i, sink);
        }
        reset_hold(press);
        press->blocked = false;
    }
}

static void update_press(int i, bool pressed, uint8_t count, uint32_t elapsed, ShortcutSink sink)
{
    Press *press = &combos.press[i];
    const Shortcut *key = &shortcuts[i];
    if (pressed)
        on_match(press, i, count, elapsed, sink);
    else
        on_release(press, key, i, count, sink);
    press->pressed = pressed;
}

void shortcuts_update(uint32_t elapsed, Inputs *inputs, bool local_mapping,
                      const ShortcutHandlers *handlers)
{
    if (!inputs || !inputs->controls.buttons_valid) {
        memset(combos.press, 0, sizeof combos.press);
        combos.previous_count = 0;
        return;
    }

    uint32_t mask = inputs->controls.buttons.mask;
    uint8_t count = __builtin_popcount(mask);
    int16_t sticks[4] = {
        inputs->controls.sticks[0],
        inputs->controls.sticks[1],
        inputs->controls.sticks[2],
        inputs->controls.sticks[3],
    };
    if (remap_update(&inputs->controls.buttons, sticks, inputs->controls.axes_valid, (int)elapsed,
                     local_mapping, handlers->remap)) {
        memset(combos.press, 0, sizeof combos.press);
        combos.previous_count = count;
        return;
    }

    for (int i = 0; i < SHORTCUT_COUNT; ++i) {
        const Shortcut *key = &shortcuts[i];
        uint32_t required = combos.masks[i];
        bool pressed = (mask & required) == required && count == key->count;
        update_press(i, pressed, count, elapsed, handlers->shortcut);
    }
    combos.previous_count = count;
}
