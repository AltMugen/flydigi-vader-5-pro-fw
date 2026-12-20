#include "input/remap.h"
#include "base/buttons.h"
#include "base/axis_math.h"
#include <stdbool.h>
#include <stddef.h>

enum {
    HOLD_MS = 1500,
    GAP_MS = 80,
    NO_KEY = UINT8_MAX, /* in place of a key of a local mapping */
};

/* The directions of one stick, in the order a stick binding numbers them. The
 * right stick's directions follow the left stick's four. */
typedef enum {
    DIRECTION_UP,
    DIRECTION_DOWN,
    DIRECTION_LEFT,
    DIRECTION_RIGHT,
    DIRECTIONS_PER_STICK,
    NO_DIRECTION = 254, /* no stick is pushed, or the push is not clear */
} Direction;

/* A push counts when its own axis reaches 90% of full deflection and the
 * other axis stays below 30%. */
enum { PUSH_MIN = 29490, CROSS_MAX = 9830 };

/* Shortcut order differs from the bit order in the input report.
 * The two trigger positions are unused for local remapping. */
static const uint8_t scan_order[24] = {
    GP_A,   GP_B,   GP_X,       GP_Y,         GP_LB,        GP_RB,         GP_SELECT, GP_START,
    GP_THL, GP_THR, GP_DPAD_UP, GP_DPAD_DOWN, GP_DPAD_LEFT, GP_DPAD_RIGHT, 0,         0,
    GP_C,   GP_Z,   GP_M1,      GP_M2,        GP_M3,        GP_M4,         GP_M5,     GP_M6,
};

static const uint8_t shortcut_ids[24] = {
    10, 13, 11, 12, 0, 1, 6, 2, 3, 7, 4, 5, NO_KEY, NO_KEY, 8, 9, 14, 15, 16, 17, 18, 19, 20, 21,
};

/* A gesture that has not begun. direction starts at a value the sticks never
 * give, so that the first look at them starts the hold. */
#define IDLE_GESTURE                                                                               \
    {.source = NO_KEY, .target = NO_KEY, .candidate = NO_KEY, .direction = UINT8_MAX}

static const RemapGesture idle_gesture = IDLE_GESTURE;

static RemapState remap = {.gesture = IDLE_GESTURE, .ignored = NO_KEY};

static void report(RemapSink sink, RemapKind kind, uint8_t from, uint8_t to)
{
    RemapEvent event = {kind, from, to};
    sink(&event);
}

static inline uint8_t lookup_button(uint8_t button)
{
    return button < 24 ? shortcut_ids[button] : NO_KEY;
}

static inline bool pressed(const Buttons *buttons, uint16_t button)
{
    uint8_t bit = 1u << (button & 7);
    unsigned index = button >> 3;
    if (index >= 4)
        return false;
    return bit & buttons->bytes[index];
}

/* Where the standard and the extra buttons lie in scan_order. */
enum { STANDARD_FIRST = 0, STANDARD_END = STANDARD_KEYS, EXTRA_FIRST = 16, EXTRA_END = 24 };

/* Looks at the positions of scan_order from first up to end. Gives the key of
 * the one pressed button, or NO_KEY when none is pressed; fails when more than one
 * is. */
static bool one_pressed(const Buttons *buttons, unsigned first, unsigned end, uint8_t *out)
{
    uint8_t selected = NO_KEY;
    for (unsigned i = first; i < end; ++i) {
        uint8_t button = scan_order[i];
        if (pressed(buttons, button)) {
            if (selected != NO_KEY)
                return false;
            selected = lookup_button(button);
        }
    }
    *out = selected;
    return true;
}

/* Gives the key of the extra button when exactly one of them is pressed. */
static bool extra_button(const Buttons *buttons, uint8_t *out)
{
    uint8_t selected;
    if (!one_pressed(buttons, EXTRA_FIRST, EXTRA_END, &selected) || selected < STANDARD_KEYS ||
        selected >= LOCAL_KEYS)
        return false;
    *out = selected;
    return true;
}

uint8_t shortcut_button(uint8_t button)
{
    return lookup_button(button);
}

void remap_init(void)
{
    remap.gesture = idle_gesture;
}

static bool in_grace_period(const Buttons *buttons, uint8_t *from, uint32_t elapsed)
{
    if (remap.gesture.target != NO_KEY && extra_button(buttons, from) &&
        *from == remap.gesture.source) {
        if ((uint32_t)remap.gesture.gap_ms + elapsed <= UINT16_MAX) {
            remap.gesture.gap_ms += elapsed;
            return remap.gesture.gap_ms <= GAP_MS;
        }
    }
    return false;
}

static Direction stick_direction(int16_t x, int16_t y)
{
    uint16_t ax = abs16(x);
    uint16_t ay = abs16(y);
    if (ay >= PUSH_MIN && ax < CROSS_MAX)
        return y > 0 ? DIRECTION_UP : DIRECTION_DOWN;
    if (ax >= PUSH_MIN && ay < CROSS_MAX)
        return x > 0 ? DIRECTION_RIGHT : DIRECTION_LEFT;
    return NO_DIRECTION;
}

/* The direction of a stick binding when exactly one stick is pushed clearly. */
static uint8_t single_direction(const int16_t *sticks, bool valid)
{
    if (!sticks || !valid)
        return NO_DIRECTION;
    Direction left = stick_direction(sticks[0], sticks[1]);
    Direction right = stick_direction(sticks[2], sticks[3]);
    if (left != NO_DIRECTION && right == NO_DIRECTION)
        return left;
    if (left == NO_DIRECTION && right != NO_DIRECTION)
        return DIRECTIONS_PER_STICK + right;
    return NO_DIRECTION;
}

/* The hold is complete: tell the caller once and wait for the release. */
static void apply(RemapSink sink, RemapKind kind, uint8_t from, uint8_t to)
{
    report(sink, kind, from, to);
    remap.gesture.applied = true;
}

static bool mapping_changed(uint8_t from, uint8_t to)
{
    return remap.gesture.source != from || remap.gesture.target != to;
}

static inline void begin_hold(uint8_t from, uint8_t to, RemapSink sink)
{
    remap.gesture.source = from;
    remap.gesture.target = to;
    remap.gesture.held_ms = 0;
    remap.gesture.gap_ms = 0;
    remap.gesture.applied = false;
    report(sink, REMAP_HOLD, from, to);
}

static void continue_hold(uint8_t from, uint8_t to, int elapsed, RemapSink sink)
{
    remap.gesture.gap_ms = 0;
    if (!remap.gesture.applied) {
        remap.gesture.held_ms += elapsed;
        if (remap.gesture.held_ms >= HOLD_MS)
            apply(sink, REMAP_BUTTON, from, to);
    }
}

static void hold_buttons(uint8_t from, uint8_t to, int elapsed, RemapSink sink)
{
    if (mapping_changed(from, to))
        begin_hold(from, to, sink);
    continue_hold(from, to, elapsed, sink);
}

/* Holding the extra button alone restores its own binding; holding it with
 * one stick pushed binds it to that direction. */
static bool hold_extra(uint8_t from, uint8_t direction, int elapsed, RemapSink sink)
{
    bool pushed = direction != NO_DIRECTION;
    if (remap.gesture.candidate != from) {
        remap_init();
        remap.gesture.candidate = from;
        report(sink, REMAP_CANDIDATE, from, from);
    }
    if (remap.gesture.direction != direction) {
        remap.gesture.direction = direction;
        remap.gesture.held_ms = 0;
        remap.gesture.applied = false;
    }
    if (!remap.gesture.applied) {
        remap.gesture.held_ms += elapsed;
        if (remap.gesture.held_ms >= HOLD_MS) {
            if (pushed)
                apply(sink, REMAP_STICK, from, direction);
            else
                apply(sink, REMAP_BUTTON, from, from);
        }
    }
    return pushed;
}

static bool match_candidate(const Buttons *buttons, uint8_t *from, uint8_t *to)
{
    uint8_t target;
    if (!one_pressed(buttons, STANDARD_FIRST, STANDARD_END, &target) || target >= STANDARD_KEYS)
        return false;
    *from = remap.gesture.candidate;
    *to = target;
    return true;
}

static bool read_pair(const Buttons *buttons, uint8_t *from, uint8_t *to)
{
    uint8_t source, target;
    if (!one_pressed(buttons, EXTRA_FIRST, EXTRA_END, &source) ||
        !one_pressed(buttons, STANDARD_FIRST, STANDARD_END, &target) || source < STANDARD_KEYS ||
        source >= LOCAL_KEYS || target >= STANDARD_KEYS)
        return false;
    *from = source;
    *to = target;
    return true;
}

/* Local mapping is off: say so once for each extra button tried with Mode. */
static void remap_when_disabled(const Buttons *buttons, RemapSink sink)
{
    uint8_t from;
    if (!pressed(buttons, GP_MODE)) {
        remap.ignored = NO_KEY;
    } else if (__builtin_popcount(buttons->mask) >= 2 && extra_button(buttons, &from) &&
               remap.ignored != from) {
        remap.ignored = from;
        report(sink, REMAP_IGNORED, from, from);
    }
    remap_init();
}

/* Mode and one more button. An extra button is the source of a binding, and
 * may be held alone. A standard button is the target for the source that was
 * picked before it, while Mode stayed held. */
static bool remap_single(const Buttons *buttons, const int16_t sticks[4], bool valid, int elapsed,
                         RemapSink sink)
{
    uint8_t from, to;
    if (extra_button(buttons, &from))
        return hold_extra(from, single_direction(sticks, valid), elapsed, sink);

    if (remap.gesture.candidate != NO_KEY && match_candidate(buttons, &from, &to)) {
        hold_buttons(from, to, elapsed, sink);
        return true;
    }
    /* Never true: it needs the lone extra button that was just ruled out.
     * Kept from the factory image, unused. */
    if (in_grace_period(buttons, &from, elapsed))
        return true;
    remap_init();
    return false;
}

/* Mode, an extra button and a standard button together. */
static bool remap_pair(const Buttons *buttons, int elapsed, RemapSink sink)
{
    uint8_t from, to;
    if (!read_pair(buttons, &from, &to)) {
        remap_init();
        return false;
    }
    hold_buttons(from, to, elapsed, sink);
    return true;
}

/* True while a remapping gesture holds the buttons, so that the caller does
 * not read them as a chord. */
bool remap_update(const Buttons *buttons, const int16_t sticks[4], bool valid, int elapsed,
                  bool enabled, RemapSink on_remap)
{
    if (!buttons) {
        remap_init();
        return false;
    }

    if (!enabled) {
        remap_when_disabled(buttons, on_remap);
        return false;
    }

    remap.ignored = NO_KEY;
    if (pressed(buttons, GP_MODE)) {
        switch (__builtin_popcount(buttons->mask)) {
            case 2:
                return remap_single(buttons, sticks, valid, elapsed, on_remap);
            case 3:
                return remap_pair(buttons, elapsed, on_remap);
            default:
                break;
        }
    }
    remap_init();
    return false;
}
