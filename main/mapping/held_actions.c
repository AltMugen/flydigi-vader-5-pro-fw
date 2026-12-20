#include "mapping/held_actions.h"
#include "base/util.h"
#include <stdbool.h>

/* Multiple mappings can hold the same key or modifier. */
static void add_ref(uint8_t *count)
{
    if (*count != UINT8_MAX)
        ++*count;
}

static bool drop_ref(uint8_t *count)
{
    if (*count)
        --*count;
    return *count == 0;
}

static int find_key(const KeyboardResult *keyboard, uint8_t code)
{
    for (int i = 0; i < keyboard->count; ++i) {
        if (keyboard->keys[i] == code)
            return i;
    }
    return -1;
}

static void press_key(MappingRuntime *rt, const Action *action)
{
    HeldOutputs *out = &rt->outputs;
    uint8_t code = action->keycode;
    uint8_t modifiers = action->modifiers;

    for (unsigned i = 0; i < ARRAY_SIZE(rt->modifier_refs); ++i) {
        uint8_t bit = 1u << i;
        if (!(modifiers & bit))
            continue;
        add_ref(&rt->modifier_refs[i]);
        out->keyboard.modifiers |= bit;
    }

    if (code && code != UINT8_MAX) {
        int index = find_key(&out->keyboard, code);
        if (index >= 0) {
            add_ref(&rt->key_refs[index]);
        } else if (out->keyboard.count < sizeof out->keyboard.keys) {
            out->keyboard.keys[out->keyboard.count] = code;
            rt->key_refs[out->keyboard.count] = 1;
            ++out->keyboard.count;
        }
    }
    out->has_keyboard = out->keyboard.count || out->keyboard.modifiers;
}

static void shift_keys(MappingRuntime *rt, int index, int last)
{
    if (index >= last)
        return;
    memmove(&rt->outputs.keyboard.keys[index], &rt->outputs.keyboard.keys[index + 1], last - index);
    memmove(&rt->key_refs[index], &rt->key_refs[index + 1], last - index);
}

static void release_key(MappingRuntime *rt, const Action *action)
{
    HeldOutputs *out = &rt->outputs;
    uint8_t code = action->keycode;
    uint8_t modifiers = action->modifiers;

    for (unsigned i = 0; i < ARRAY_SIZE(rt->modifier_refs); ++i) {
        uint8_t bit = 1u << i;
        if (!(modifiers & bit))
            continue;
        if (drop_ref(&rt->modifier_refs[i]))
            out->keyboard.modifiers &= (uint8_t)~bit;
    }

    if (code && code != UINT8_MAX) {
        int index = find_key(&out->keyboard, code);
        if (index >= 0 && drop_ref(&rt->key_refs[index])) {
            int last = out->keyboard.count - 1;
            shift_keys(rt, index, last);
            out->keyboard.count = last;
            out->keyboard.keys[out->keyboard.count] = 0;
            rt->key_refs[out->keyboard.count] = 0;
        }
    }
    out->has_keyboard = out->keyboard.count || out->keyboard.modifiers;
}

/* Set what an analog action holds: its values while it is held, zeros once it
 * is released. A stick or a trigger also takes over the measured axis while
 * it is held. False for an action that is not analog. */
static bool hold_analog(HeldOutputs *out, const Action *action, bool held)
{
    int8_t x = 0, y = 0;
    if (held) {
        x = action->x;
        y = action->y;
    }
    switch (action->type) {
        case ACTION_MOVE:
            out->analog.move_x = x;
            out->analog.move_y = y;
            break;
        case ACTION_SCROLL:
            out->analog.scroll = x;
            break;
        case ACTION_LEFT_STICK:
            out->analog.left_stick[0] = x;
            out->analog.left_stick[1] = y;
            out->force_left = held;
            break;
        case ACTION_RIGHT_STICK:
            out->analog.right_stick[0] = x;
            out->analog.right_stick[1] = y;
            out->force_right = held;
            break;
        case ACTION_LEFT_TRIGGER:
            out->analog.left_trigger = held ? expand_trigger(action->code) : 0;
            out->force_lt = held;
            break;
        case ACTION_RIGHT_TRIGGER:
            out->analog.right_trigger = held ? expand_trigger(action->code) : 0;
            out->force_rt = held;
            break;
        case ACTION_MOTION:
            out->analog.motion[0] = (uint8_t)x;
            out->analog.motion[1] = (uint8_t)y;
            break;
        default:
            return false;
    }
    out->has_analog = held;
    return true;
}

static bool mouse_down(const MouseResult *mouse)
{
    for (unsigned i = 0; i < sizeof mouse->buttons; ++i) {
        if (mouse->buttons[i])
            return true;
    }
    return false;
}

bool press_action(MappingRuntime *rt, const Action *action)
{
    HeldOutputs *out = &rt->outputs;
    switch (action->type) {
        case ACTION_BUTTON:
            if (action->code >= KEY_COUNT)
                return false;
            hold_button(rt, action->code);
            return true;
        case ACTION_KEY:
            press_key(rt, action);
            return true;
        case ACTION_MOUSE:
            if (action->code < sizeof out->mouse.buttons) {
                out->mouse.buttons[action->code] = true;
                out->has_mouse = true;
            }
            return true;
        case ACTION_MEDIA:
            out->media.code = action->code;
            out->has_media = true;
            return true;
        default:
            return hold_analog(out, action, true);
    }
}

bool release_action(MappingRuntime *rt, const Action *action)
{
    HeldOutputs *out = &rt->outputs;
    switch (action->type) {
        case ACTION_BUTTON:
            if (action->code >= KEY_COUNT)
                return false;
            release_button(rt, action->code);
            return true;
        case ACTION_KEY:
            release_key(rt, action);
            return true;
        case ACTION_MOUSE:
            if (action->code < sizeof out->mouse.buttons) {
                out->mouse.buttons[action->code] = false;
                out->has_mouse = mouse_down(&out->mouse);
            }
            return true;
        case ACTION_MEDIA:
            out->media.code = UINT8_MAX;
            out->has_media = false;
            return true;
        case ACTION_MOVE:
            /* The remainder of a released move is dropped. */
            rt->mouse_x = 0;
            rt->mouse_y = 0;
            return hold_analog(out, action, false);
        default:
            return hold_analog(out, action, false);
    }
}

/* A move action gives its speed in twentieths of a count per sample. The
 * remainder stays in the sum for the next sample. */
enum { MOVE_UNITS_PER_COUNT = 20 };

int8_t mouse_delta(int16_t *sum, int8_t delta)
{
    if (delta) {
        *sum = (int16_t)(*sum + delta);
        int16_t steps = 0;
        if (*sum >= MOVE_UNITS_PER_COUNT) {
            do {
                *sum -= MOVE_UNITS_PER_COUNT;
                ++steps;
            } while (*sum >= MOVE_UNITS_PER_COUNT);
        } else {
            while (*sum <= -MOVE_UNITS_PER_COUNT) {
                *sum += MOVE_UNITS_PER_COUNT;
                --steps;
            }
        }
        if (steps > INT8_MAX)
            return INT8_MAX;
        if (steps < INT8_MIN)
            return INT8_MIN;
        return (int8_t)steps;
    }
    *sum = 0;
    return 0;
}

void hold_button(MappingRuntime *rt, uint8_t button)
{
    if (!rt || button >= KEY_COUNT)
        return;
    if (rt->holds[button] < UINT8_MAX) {
        ++rt->holds[button];
        rt->held |= 1u << button;
    }
}

void release_button(MappingRuntime *rt, uint8_t button)
{
    if (!rt || button >= KEY_COUNT || !rt->holds[button])
        return;
    if (!--rt->holds[button])
        rt->held &= ~(1u << button);
}

void clear_buttons(MappingRuntime *rt)
{
    if (rt) {
        memset(rt->holds, 0, sizeof rt->holds);
        rt->held = 0;
    }
}
