#include "shortcuts.h"
#include "calibration.h"
#include "haptics/pulse.h"
#include "lighting/display.h"
#include "protocol/log.h"
#include "protocol/signals.h"
#include "system/events.h"
#include "system/pairing.h"
#include "system/power.h"
#include "system/settings.h"
#include "system/sleep.h"
#include "system/status.h"
#include <stdbool.h>
#include <string.h>

typedef struct {
    uint8_t buttons[3];
    uint8_t count;
    uint32_t min_ms, max_ms;
    enum { SIMPLE_PRESS, SHORT_PRESS, LONG_PRESS } trigger;
    void (*action)(void);
} Shortcut;

static uint8_t mode_switch;
static uint8_t reset_pending;
static uint16_t reset_delay;

static void reserved_shortcut(void) {}

static void menu_home(void)
{
    uint8_t mode = link_state()->mode;
    uint8_t transport = link_state()->transport;
    uint8_t link = link_state()->link;
    if (can_send_menu_home(mode, transport, link))
        signal_menu_home();
}

static void home_sleep(void)
{
    trace_log("[COMBO] HOME sleep\r\n");
    request_sleep();
}

static void home_long(void)
{
    trace_log("[COMBO] HOME long press\r\n");
    record_event(1, 2, 0);
    record_event(15, 0, 0);
}

static void home_short(void)
{
    trace_log("[COMBO] HOME short press\r\n");
    record_event(1, 1, 0);
    record_event(16, 0, 0);
}

static void request_turbo(uint8_t button, bool extra)
{
    if (!settings()->global.local_mapping) {
        trace_log("mbx Co Turbo blocked (local_map off)");
        return;
    }
    uint8_t source = shortcut_button(button);
    bool valid = extra ? source >= STANDARD_KEYS && source < LOCAL_KEYS : source < LOCAL_KEYS;
    if (!valid)
        return;
    LocalEdit edit;
    memset(&edit, 0, sizeof edit);
    edit.operation = LOCAL_EDIT_TURBO;
    edit.slot = settings()->slot;
    edit.source = source;
    edit.target = extra ? 0 : source;
    trace_log("mbx Co Turbo s%u b%u", edit.slot, source);
    request_edit(&edit);
}

static void toggle_turbo(uint8_t button)
{
    request_turbo(button, false);
}

static void toggle_turbo_thr(void)
{
    toggle_turbo(GP_THR);
}
static void toggle_turbo_thl(void)
{
    toggle_turbo(GP_THL);
}
static void toggle_turbo_rt(void)
{
    toggle_turbo(GP_RT);
}
static void toggle_turbo_lt(void)
{
    toggle_turbo(GP_LT);
}
static void toggle_turbo_rb(void)
{
    toggle_turbo(GP_RB);
}
static void toggle_turbo_lb(void)
{
    toggle_turbo(GP_LB);
}
static void toggle_turbo_y(void)
{
    toggle_turbo(GP_Y);
}
static void toggle_turbo_x(void)
{
    toggle_turbo(GP_X);
}
static void toggle_turbo_b(void)
{
    toggle_turbo(GP_B);
}
static void toggle_turbo_a(void)
{
    toggle_turbo(GP_A);
}
static void toggle_turbo_dpad_left(void)
{
    toggle_turbo(GP_DPAD_LEFT);
}
static void toggle_turbo_dpad_down(void)
{
    toggle_turbo(GP_DPAD_DOWN);
}
static void toggle_turbo_dpad_right(void)
{
    toggle_turbo(GP_DPAD_RIGHT);
}
static void toggle_turbo_dpad_up(void)
{
    toggle_turbo(GP_DPAD_UP);
}

static void toggle_extra_turbo(uint8_t button)
{
    request_turbo(button, true);
}

static void toggle_turbo_m6(void)
{
    toggle_extra_turbo(GP_M6);
}
static void toggle_turbo_m5(void)
{
    toggle_extra_turbo(GP_M5);
}
static void toggle_turbo_m4(void)
{
    toggle_extra_turbo(GP_M4);
}
static void toggle_turbo_m3(void)
{
    toggle_extra_turbo(GP_M3);
}
static void toggle_turbo_m2(void)
{
    toggle_extra_turbo(GP_M2);
}
static void toggle_turbo_m1(void)
{
    toggle_extra_turbo(GP_M1);
}
static void toggle_turbo_z(void)
{
    toggle_extra_turbo(GP_Z);
}
static void toggle_turbo_c(void)
{
    toggle_extra_turbo(GP_C);
}

static void request_test_2(void)
{
    request_test(2);
}
static void request_test_0(void)
{
    request_test(0);
}
static void request_test_1(void)
{
    request_test(1);
}

static void finish_calibration(void)
{
    request_calibration_end();
}
static void start_calibration(void)
{
    request_calibration();
}

static void select_mode(uint8_t direction)
{
    uint8_t mode = shortcut_mode(direction, mode_switch, link_state()->transport);
    if (mode && mode != link_state()->mode)
        request_mode(mode);
}

static void mode_right(void)
{
    select_mode(2);
}
static void mode_left(void)
{
    select_mode(1);
}
static void mode_up(void)
{
    select_mode(0);
}

static inline uint8_t pairing_target(void)
{
    uint8_t mode = link_state()->mode;
    if (mode_switch == 2)
        return mode == 6 ? 6 : 2;
    if (mode != 1 && mode != 3 && link_state()->transport)
        return mode;
    return 0;
}

static void clear_pairing(void)
{
    uint8_t target = pairing_target();
    if (target) {
        reset_mode_pairing(target);
        if (target != link_state()->mode)
            request_mode(target);
        else
            show_pairing();
    } else if (link_state()->mode == 1 || link_state()->mode == 3 || !link_state()->transport) {
        signal_pairing();
    } else {
        reset_current_pairing();
        restart_pairing();
    }
    queue_notice("PAIR_CLEARED");
}

static void request_factory_reset(void)
{
    trace_log("[COMBO] factory reset\r\n");
    if (reset_pending)
        return;
    Pulse pulse = {0, 64, 64, 200, 0, 1};
    play_pulse(pulse);
    reset_delay = 220;
    reset_pending = 1;
}

static inline int select_slot(uint8_t slot)
{
    if (!settings()->global.quick_switch)
        return -1;
    play_pulse((Pulse){.type = 3});
    request_slot(0, slot);
    return 0;
}

static void slot_x(void)
{
    select_slot(2);
}
static void slot_a(void)
{
    select_slot(0);
}
static void slot_b(void)
{
    select_slot(1);
}
static void slot_y(void)
{
    select_slot(3);
}

/* Tap actions fire on release. The firmware checks only the upper time limit. */
#define TAP      2, 400, SHORT_PRESS
#define HOLD(ms) ms, UINT32_MAX, LONG_PRESS

static const Shortcut shortcuts[] = {
    {{GP_SELECT, GP_START, GP_MENU}, 3, HOLD(5000), request_factory_reset},
    {{GP_MENU, GP_HOME}, 2, HOLD(3000), clear_pairing},
    {{GP_MENU, GP_DPAD_UP}, 2, HOLD(3000), mode_up},
    {{GP_MENU, GP_DPAD_LEFT}, 2, HOLD(3000), mode_left},
    {{GP_MENU, GP_DPAD_RIGHT}, 2, HOLD(3000), mode_right},
    {{GP_SELECT, GP_START, GP_DPAD_UP}, 3, HOLD(3000), start_calibration},
    {{GP_SELECT, GP_START, GP_DPAD_UP}, 3, TAP, finish_calibration},
    {{GP_LB, GP_START, GP_DPAD_DOWN}, 3, HOLD(3000), request_test_1},
    {{GP_LB, GP_START, GP_DPAD_RIGHT}, 3, HOLD(3000), request_test_0},
    {{GP_LB, GP_START, GP_DPAD_LEFT}, 3, HOLD(3000), reserved_shortcut},
    {{GP_LB, GP_RB, GP_START}, 3, HOLD(3000), request_test_2},
    {{GP_MENU, GP_A}, 2, TAP, slot_a},
    {{GP_MENU, GP_B}, 2, TAP, slot_b},
    {{GP_MENU, GP_X}, 2, TAP, slot_x},
    {{GP_MENU, GP_Y}, 2, TAP, slot_y},
    {{GP_MODE, GP_C}, 2, TAP, toggle_turbo_c},
    {{GP_MODE, GP_Z}, 2, TAP, toggle_turbo_z},
    {{GP_MODE, GP_M1}, 2, TAP, toggle_turbo_m1},
    {{GP_MODE, GP_M2}, 2, TAP, toggle_turbo_m2},
    {{GP_MODE, GP_M3}, 2, TAP, toggle_turbo_m3},
    {{GP_MODE, GP_M4}, 2, TAP, toggle_turbo_m4},
    {{GP_MODE, GP_M5}, 2, TAP, toggle_turbo_m5},
    {{GP_MODE, GP_M6}, 2, TAP, toggle_turbo_m6},
    {{GP_MODE, GP_DPAD_UP}, 2, TAP, toggle_turbo_dpad_up},
    {{GP_MODE, GP_DPAD_RIGHT}, 2, TAP, toggle_turbo_dpad_right},
    {{GP_MODE, GP_DPAD_DOWN}, 2, TAP, toggle_turbo_dpad_down},
    {{GP_MODE, GP_DPAD_LEFT}, 2, TAP, toggle_turbo_dpad_left},
    {{GP_MODE, GP_A}, 2, TAP, toggle_turbo_a},
    {{GP_MODE, GP_B}, 2, TAP, toggle_turbo_b},
    {{GP_MODE, GP_X}, 2, TAP, toggle_turbo_x},
    {{GP_MODE, GP_Y}, 2, TAP, toggle_turbo_y},
    {{GP_MODE, GP_LB}, 2, TAP, toggle_turbo_lb},
    {{GP_MODE, GP_RB}, 2, TAP, toggle_turbo_rb},
    {{GP_MODE, GP_LT}, 2, TAP, toggle_turbo_lt},
    {{GP_MODE, GP_RT}, 2, TAP, toggle_turbo_rt},
    {{GP_MODE, GP_THL}, 2, TAP, toggle_turbo_thl},
    {{GP_MODE, GP_THR}, 2, TAP, toggle_turbo_thr},
    {{GP_HOME}, 1, TAP, home_short},
    {{GP_HOME}, 1, HOLD(2000), home_long},
    {{GP_HOME}, 1, HOLD(5000), home_sleep},
    {{GP_MENU, GP_HOME}, 2, TAP, menu_home},
};

enum { SHORTCUT_COUNT = sizeof shortcuts / sizeof shortcuts[0] };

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

static const char log_short[] = "mbx Co Short %u";
static const char log_hold[] = "mbx Co Trig %u";
static const char log_simple[] = "mbx Co Simple %u";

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
                run_shortcut(key, log_hold, i);
        } else {
            /* Releasing part of a larger chord must not start a tap. */
            if (!press->pressed && combos.previous_count > count)
                press->blocked = 1;
            press->elapsed += elapsed;
            if (press->elapsed >= key->max_ms)
                press->fired = 1;
        }
    } else if (hold_elapsed(press, key, elapsed)) {
        run_shortcut(key, log_simple, i);
    }
}

static void on_release(Press *press, const Shortcut *key, unsigned i, uint8_t count)
{
    if (key->trigger == SIMPLE_PRESS) {
        reset_hold(press);
    } else if (key->trigger == LONG_PRESS) {
        reset_hold(press);
    } else {
        if (press->pressed) {
            if (count > key->count)
                press->blocked = 1;
            if (!press->fired && !press->blocked && press->elapsed < key->max_ms)
                run_shortcut(key, log_short, i);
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
        inputs->controls.sticks[0],
        inputs->controls.sticks[1],
        inputs->controls.sticks[2],
        inputs->controls.sticks[3],
    };
    if (remap_update(&inputs->controls.buttons, sticks, inputs->controls.axes_valid,
                     (int)elapsed)) {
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
