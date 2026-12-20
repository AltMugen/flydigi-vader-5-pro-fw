#include "shortcuts.h"
#include <stdbool.h>
#include <stddef.h>

enum {
    HOLD_MS = 1500,
    GAP_MS = 80,
    NO_DIRECTION = 254,
};

/* Shortcut order differs from the bit order in the input report.
 * The two trigger positions are unused for local remapping. */
static const uint8_t scan_order[24] = {
    GP_A,   GP_B,   GP_X,       GP_Y,         GP_LB,        GP_RB,         GP_SELECT, GP_START,
    GP_THL, GP_THR, GP_DPAD_UP, GP_DPAD_DOWN, GP_DPAD_LEFT, GP_DPAD_RIGHT, 0,         0,
    GP_C,   GP_Z,   GP_M1,      GP_M2,        GP_M3,        GP_M4,         GP_M5,     GP_M6,
};

static const uint8_t shortcut_ids[24] = {
    10,        13,        11, 12, 0,  1,  6,  2,  3,  7,  4,  5,
    UINT8_MAX, UINT8_MAX, 8,  9,  14, 15, 16, 17, 18, 19, 20, 21,
};

static uint8_t remap_source = UINT8_MAX;
static uint8_t remap_target = UINT8_MAX;
static uint8_t remap_candidate = UINT8_MAX;
static uint8_t remap_direction = UINT8_MAX;
static uint8_t remap_ignored = UINT8_MAX;
static uint32_t remap_held_ms;
static uint16_t remap_gap_ms;
static uint8_t remap_applied;

static RemapSink sink;

static void report(RemapKind kind, uint8_t from, uint8_t to)
{
    RemapEvent event = {kind, from, to};
    sink(&event);
}

static inline uint8_t lookup_button(uint8_t button)
{
    return button < 24 ? shortcut_ids[button] : UINT8_MAX;
}

static inline int pressed(const Buttons *buttons, uint16_t button)
{
    uint8_t bit = 1u << (button & 7);
    unsigned index = button >> 3;
    if (index >= 4)
        return 0;
    return bit & buttons->bytes[index];
}

/* Where the standard and the extra buttons lie in scan_order. */
enum { STANDARD_FIRST = 0, STANDARD_END = STANDARD_KEYS, EXTRA_FIRST = 16, EXTRA_END = 24 };

/* Looks at the positions of scan_order from first up to end. Gives the key of
 * the one pressed button, or UINT8_MAX when none is pressed; fails when more than
 * one is. */
static bool one_pressed(const Buttons *buttons, unsigned first, unsigned end, uint8_t *out)
{
    uint8_t selected = UINT8_MAX;
    for (unsigned i = first; i < end; ++i) {
        uint8_t button = scan_order[i];
        if (pressed(buttons, button)) {
            if (selected != UINT8_MAX)
                return false;
            selected = lookup_button(button);
        }
    }
    *out = selected;
    return true;
}

static int extra_button(const Buttons *buttons, uint8_t *out)
{
    uint8_t selected;
    if (!one_pressed(buttons, EXTRA_FIRST, EXTRA_END, &selected) || selected < STANDARD_KEYS ||
        selected >= LOCAL_KEYS)
        return -1;
    *out = selected;
    return 0;
}

uint8_t shortcut_button(uint8_t button)
{
    return lookup_button(button);
}

void remap_init(void)
{
    remap_source = UINT8_MAX;
    remap_target = UINT8_MAX;
    remap_candidate = UINT8_MAX;
    remap_held_ms = 0;
    remap_gap_ms = 0;
    remap_applied = 0;
    remap_direction = UINT8_MAX;
}

static int in_grace_period(const Buttons *buttons, uint8_t *from, uint32_t elapsed)
{
    if (remap_target != UINT8_MAX && !extra_button(buttons, from) && *from == remap_source) {
        if ((uint32_t)remap_gap_ms + elapsed <= UINT16_MAX) {
            remap_gap_ms += elapsed;
            return remap_gap_ms <= GAP_MS;
        }
    }
    return 0;
}

static int mode_plus_one(uint8_t count)
{
    if (count == 2)
        return 1;
    return 0;
}

static int mode_pressed(const Buttons *buttons)
{
    if (!pressed(buttons, GP_MODE))
        return 0;
    return 1;
}

static uint8_t button_count(const Buttons *buttons)
{
    uint8_t count = 0;
    for (unsigned i = 0; i < 4; ++i) {
        uint8_t byte = buttons->bytes[i];
        while (byte) {
            count += byte & 1;
            byte >>= 1;
        }
    }
    return count;
}

static int stick_direction(int16_t x, int16_t y, uint8_t base, uint8_t *out)
{
    uint16_t ax = x < 0 ? -x : x;
    uint16_t ay = y < 0 ? -y : y;
    /* The main axis must reach 90%, the other must stay below 30%. */
    if (ay >= 29490 && ax < 9830) {
        if (y > 0)
            *out = base;
        else
            *out = base + 1;
        return 0;
    }
    if (ax >= 29490 && ay < 9830) {
        if (x > 0)
            *out = base + 3;
        else
            *out = base + 2;
        return 0;
    }
    return -1;
}

static int single_direction(const int16_t *sticks, uint8_t valid, uint8_t *out)
{
    if (!sticks || !valid)
        return -1;
    uint8_t left = UINT8_MAX, right = UINT8_MAX;
    int l = stick_direction(sticks[0], sticks[1], 0, &left);
    int r = stick_direction(sticks[2], sticks[3], 4, &right);
    if (!l && r)
        *out = left;
    else if (l && !r)
        *out = right;
    else
        return -1;
    return 0;
}

/* The hold is complete: tell the caller once and wait for the release. */
static void apply(RemapKind kind, uint8_t from, uint8_t to)
{
    report(kind, from, to);
    remap_applied = 1;
}

static int mapping_changed(uint8_t from, uint8_t to)
{
    return remap_source != from || remap_target != to;
}

static inline void begin_hold(uint8_t from, uint8_t to)
{
    remap_source = from;
    remap_target = to;
    remap_held_ms = 0;
    remap_gap_ms = 0;
    remap_applied = 0;
    report(REMAP_HOLD, from, to);
}

static void continue_hold(uint8_t from, uint8_t to, int elapsed)
{
    remap_gap_ms = 0;
    if (!remap_applied) {
        remap_held_ms += elapsed;
        if (remap_held_ms >= HOLD_MS)
            apply(REMAP_BUTTON, from, to);
    }
}

static void hold_buttons(uint8_t from, uint8_t to, int elapsed)
{
    if (mapping_changed(from, to))
        begin_hold(from, to);
    continue_hold(from, to, elapsed);
}

/* Holding the extra button alone restores its own binding. */
static uint8_t hold_extra(uint8_t from, uint8_t axis, uint8_t direction, int status, int elapsed)
{
    if (remap_candidate != from) {
        remap_candidate = from;
        remap_source = UINT8_MAX;
        remap_target = UINT8_MAX;
        remap_held_ms = 0;
        remap_gap_ms = 0;
        remap_applied = 0;
        remap_direction = UINT8_MAX;
        report(REMAP_CANDIDATE, from, from);
    }
    if (remap_direction != direction) {
        remap_direction = direction;
        remap_held_ms = 0;
        remap_applied = 0;
    }
    if (!remap_applied) {
        remap_held_ms += elapsed;
        if (remap_held_ms >= HOLD_MS) {
            if (status == 0)
                apply(REMAP_STICK, from, axis);
            else
                apply(REMAP_BUTTON, from, from);
        }
    }
    return status == 0;
}

static int match_candidate(const Buttons *buttons, uint8_t *from, uint8_t *to)
{
    uint8_t target;
    if (!one_pressed(buttons, STANDARD_FIRST, STANDARD_END, &target) || target >= STANDARD_KEYS)
        return -1;
    *from = remap_candidate;
    *to = target;
    return 0;
}

static int read_pair(const Buttons *buttons, uint8_t *from, uint8_t *to)
{
    uint8_t source, target;
    if (!one_pressed(buttons, EXTRA_FIRST, EXTRA_END, &source) ||
        !one_pressed(buttons, STANDARD_FIRST, STANDARD_END, &target) || source < STANDARD_KEYS ||
        source >= LOCAL_KEYS || target >= STANDARD_KEYS)
        return -1;
    *from = source;
    *to = target;
    return 0;
}

uint8_t remap_update(const Buttons *buttons, const int16_t sticks[4], uint8_t valid, int elapsed,
                     bool enabled, RemapSink on_remap)
{
    if (!buttons) {
        remap_init();
        return 0;
    }

    sink = on_remap;
    uint8_t from, to;
    if (!enabled) {
        if (mode_pressed(buttons)) {
            if (button_count(buttons) >= 2 && extra_button(buttons, &from) == 0 &&
                remap_ignored != from) {
                remap_ignored = from;
                report(REMAP_IGNORED, from, from);
            }
        } else {
            remap_ignored = UINT8_MAX;
        }
        remap_init();
        return 0;
    }

    remap_ignored = UINT8_MAX;
    if (!pressed(buttons, GP_MODE)) {
        remap_init();
        return 0;
    }

    /* Mode + extra selects the source. The target may arrive with it
     * or separately while Mode remains held. */
    bool waiting_for_target = false;
    uint8_t count = button_count(buttons);
    if (mode_plus_one(count)) {
        if (!extra_button(buttons, &from)) {
            uint8_t axis = UINT8_MAX;
            int status = single_direction(sticks, valid, &axis);
            uint8_t direction = status == 0 ? axis : NO_DIRECTION;
            return hold_extra(from, axis, direction, status, elapsed);
        }
        waiting_for_target = true;
    } else if (count == 3) {
        if (read_pair(buttons, &from, &to) < 0) {
            remap_init();
            return 0;
        }
        hold_buttons(from, to, elapsed);
        return 1;
    }

    if (waiting_for_target) {
        if (remap_candidate != UINT8_MAX && match_candidate(buttons, &from, &to) == 0) {
            if (mapping_changed(from, to))
                begin_hold(from, to);
            continue_hold(from, to, elapsed);
            return 1;
        }
        if (in_grace_period(buttons, &from, elapsed))
            return 1;
    }
    remap_init();
    return 0;
}
