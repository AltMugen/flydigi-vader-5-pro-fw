#include "shortcuts.h"
#include "protocol/log.h"
#include "system/settings.h"
#include <string.h>

extern const char log_combo_simple[];
extern const char log_combo_trigger[];
extern const char log_combo_short[];
extern uint8_t mode_switch;
extern uint8_t reset_pending;
extern uint16_t reset_delay;

typedef struct {
    uint32_t elapsed;
    uint8_t fired, pressed, blocked;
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

static inline void run_shortcut(const Shortcut *key, const char *message, unsigned index)
{
    trace_log(message, index);
    if (key->action)
        key->action();
}

static inline int hold_elapsed(Press *press, const Shortcut *key, uint32_t elapsed)
{
    press->elapsed += elapsed;
    if (!press->fired && press->elapsed >= key->min_ms) {
        press->fired = 1;
        return 1;
    }
    return 0;
}

static void reset_hold(Press *press)
{
    press->elapsed = 0;
    press->fired = 0;
}

static void on_match(Press *press, unsigned i, uint8_t count, uint32_t elapsed)
{
    const Shortcut *key = &shortcuts[i];
    if (key->trigger != SIMPLE_PRESS) {
        if (key->trigger == LONG_PRESS) {
            if (hold_elapsed(press, key, elapsed))
                run_shortcut(key, log_combo_trigger, i);
        } else {
            /* Releasing part of a larger chord must not start a tap. */
            if (!press->pressed && combos.previous_count > count)
                press->blocked = 1;
            press->elapsed += elapsed;
            if (press->elapsed >= key->max_ms)
                press->fired = 1;
        }
    } else if (hold_elapsed(press, key, elapsed)) {
        run_shortcut(key, log_combo_simple, i);
    }
}

static void on_release(Press *press, const Shortcut *key, unsigned i, uint8_t count)
{
    /* The release build keeps the two hold resets separate. */
    if (key->trigger == SIMPLE_PRESS) {
        reset_hold(press);
    } else if (key->trigger == LONG_PRESS) {
        reset_hold(press);
    } else {
        if (press->pressed) {
            if (count > key->count)
                press->blocked = 1;
            if (!press->fired && !press->blocked && press->elapsed < key->max_ms)
                run_shortcut(key, log_combo_short, i);
        }
        reset_hold(press);
        press->blocked = 0;
    }
}

static void update_press(int i, uint8_t pressed, uint8_t count, uint32_t elapsed)
{
    Press *press = &combos.press[i];
    const Shortcut *key = &shortcuts[i];
    if (pressed)
        on_match(press, i, count, elapsed);
    else
        on_release(press, key, i, count);
    press->pressed = pressed;
}

void shortcuts_update(uint32_t elapsed, Inputs *inputs)
{
    if (reset_pending) {
        if (reset_delay > elapsed) {
            reset_delay -= elapsed;
        } else {
            reset_delay = 0;
            reset_pending = 0;
            request_reset(0xfd);
        }
    }

    if (!inputs || !inputs->controls.buttons_valid) {
        memset(combos.press, 0, sizeof combos.press);
        combos.previous_count = 0;
        mode_switch = 0;
        return;
    }

    mode_switch = inputs->switches.mode;
    uint32_t mask = inputs->controls.buttons.mask;
    uint8_t count = __builtin_popcount(mask);
    int16_t sticks[4] = {
        inputs->controls.sticks[0], inputs->controls.sticks[1],
        inputs->controls.sticks[2], inputs->controls.sticks[3],
    };
    if (remap_update(&inputs->controls.buttons, sticks, inputs->controls.axes_valid, elapsed)) {
        memset(combos.press, 0, sizeof combos.press);
        combos.previous_count = count;
        return;
    }

    for (int i = 0; i < SHORTCUT_COUNT; ++i) {
        const Shortcut *key = &shortcuts[i];
        uint32_t required = combos.masks[i];
        uint8_t pressed = (mask & required) == required && count == key->count;
        update_press(i, pressed, count, elapsed);
    }
    combos.previous_count = count;
}
