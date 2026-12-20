#include "mapping/hid_report.h"
#include <stdbool.h>

enum {
    REPORT_KEYS = 3,   /* key slots in the keyboard report */
    MOUSE_BUTTONS = 5, /* mouse buttons the report carries */
    /* MediaResult.code: 0..7 are bits of the consumer report. 8..12 and
     * 100..112 are bits of the system report, the second range counted from
     * bit 0. */
    CONSUMER_CODES = 8,
    SYSTEM_DIRECT_LAST = 12,
    SYSTEM_FIRST = 100,
    SYSTEM_LAST = 112
};

/* What the last reports carried, so that the next ones can release it.
 * make_reports() and media_report() update it. */
static struct {
    uint8_t modifiers, keys[REPORT_KEYS];
    uint8_t mouse; /* the mouse buttons, as a mask */
    uint8_t media; /* the MediaResult.code, UINT8_MAX for none */
    bool system;   /* the media key went out in the system report */
} last = {.media = UINT8_MAX};

static inline bool pending_release(void)
{
    if (last.modifiers || last.keys[0] || last.keys[1] || last.keys[2] || last.mouse)
        return true;
    return last.media != UINT8_MAX;
}

static inline bool previous_keys(void)
{
    return last.modifiers || last.keys[0] || last.keys[1] || last.keys[2];
}

static inline int8_t clip_wheel(int wheel)
{
    if (wheel > INT8_MAX)
        return INT8_MAX;
    if (wheel < INT8_MIN)
        return INT8_MIN;
    return (int8_t)wheel;
}

static inline uint8_t mouse_buttons(const uint8_t *buttons)
{
    uint8_t mask = 0;
    for (unsigned i = 0; i < MOUSE_BUTTONS; ++i) {
        if (buttons[i])
            mask |= 1u << i;
    }

    /* Some actions put a single packed mask in the first byte. */
    if (mask == 1 && buttons[0] > 1 && !buttons[1] && !buttons[2] && !buttons[3] && !buttons[4])
        mask = buttons[0] & ((1u << MOUSE_BUTTONS) - 1);
    return mask;
}

static inline uint16_t system_code(uint8_t code)
{
    if (code >= SYSTEM_FIRST && code <= SYSTEM_LAST)
        return 1u << (code - SYSTEM_FIRST);
    if (code >= CONSUMER_CODES && code <= SYSTEM_DIRECT_LAST)
        return 1u << code;
    return 0;
}

static inline uint8_t media_report(KeyboardMouse *out, const HeldOutputs *result)
{
    uint8_t flags = 0;
    uint8_t current = UINT8_MAX;
    bool system_group = false;
    bool active = false;
    uint8_t code = result->media.code;

    if (result->has_media && code != UINT8_MAX) {
        if (code < CONSUMER_CODES) {
            uint8_t key = 1u << code;
            if (key) {
                out->consumer_keys = key;
                current = code;
                active = true;
                flags |= CONSUMER_CONTROL;
            }
        } else {
            uint16_t key = system_code(code);
            if (key) {
                out->system_keys = key;
                current = code;
                active = true;
                system_group = true;
                flags |= SYSTEM_CONTROL;
            }
        }
    }

    /* A release goes to the same report as the preceding press. */
    if (!active && last.media != UINT8_MAX) {
        if (last.system)
            flags |= SYSTEM_CONTROL;
        else
            flags |= CONSUMER_CONTROL;
    }
    last.media = current;
    last.system = system_group;
    return flags;
}

void make_reports(KeyboardMouse *out, const HeldOutputs *result)
{
    uint8_t flags = 0;
    bool has_keyboard = result->has_keyboard;
    bool has_mouse = result->has_mouse;
    bool has_media = result->has_media;
    bool has_analog = result->has_analog;

    if (has_keyboard || has_mouse || has_media || has_analog || pending_release()) {
        out->flags = 0;
        out->modifiers = 0;
        out->keys[0] = 0;
        out->keys[1] = 0;
        out->keys[2] = 0;
        out->mouse_buttons = 0;
        out->dx = 0;
        out->dy = 0;
        out->wheel = 0;
        out->consumer_keys = 0;
        out->system_keys = 0;

        uint8_t modifiers = 0;
        uint8_t keys[REPORT_KEYS] = {0, 0, 0};
        if (has_keyboard) {
            modifiers = result->keyboard.modifiers;
            for (uint8_t i = 0; i < REPORT_KEYS && i < result->keyboard.count; ++i)
                keys[i] = result->keyboard.keys[i];
        }
        if (previous_keys() || has_keyboard) {
            flags |= KEYBOARD;
            out->modifiers = modifiers;
            out->keys[0] = keys[0];
            out->keys[1] = keys[1];
            out->keys[2] = keys[2];
            last.modifiers = modifiers;
            last.keys[0] = keys[0];
            last.keys[1] = keys[1];
            last.keys[2] = keys[2];
        }

        uint8_t buttons = mouse_buttons(result->mouse.raw_buttons);
        out->mouse_buttons = buttons;
        int dx = 0, dy = 0, wheel = 0;
        if (has_mouse && (result->mouse.dx || result->mouse.dy || result->mouse.wheel)) {
            dx = (int)result->mouse.dx;
            dy = (int)result->mouse.dy;
            wheel = (int)result->mouse.wheel;
        }
        if (has_analog &&
            (result->analog.move_x || result->analog.move_y || result->analog.scroll)) {
            dx += result->analog.move_x;
            dy += result->analog.move_y;
            wheel += result->analog.scroll;
        }
        if (buttons || last.mouse || dx || dy || wheel) {
            flags |= MOUSE;
            out->dx = (int16_t)dx;
            out->dy = (int16_t)dy;
            out->wheel = clip_wheel(wheel);
        }
        last.mouse = buttons;
        flags |= media_report(out, result);
    }
    out->flags = flags;
}
