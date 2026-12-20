#include "mapping/xmul.h"
#include "mapping/action.h"
#include "mapping/edit.h"
#include "mapping/format.h"
#include "mapping/keys.h"
#include <stdbool.h>

static int sign_of(int value)
{
    return (value > 0) - (value < 0);
}

/* Axis actions store signed X and Y. Only a non-zero cardinal direction
 * counts as a stick binding, whatever its size. */
static bool read_direction(uint8_t type, int x, int y, uint8_t *direction)
{
    for (uint8_t i = 0; i < STICK_DIRECTIONS; ++i) {
        const StickDirection *known = &stick_directions[i];
        if (known->type == type && sign_of(known->x) == sign_of(x) &&
            sign_of(known->y) == sign_of(y)) {
            *direction = i;
            return true;
        }
    }
    return false;
}

/* What the bindings of one key amount to. A key can have several activators
 * and each of them several actions; every class of action remembers the last
 * valid target it saw. */
typedef struct {
    bool found, turbo, button, stick, other;
    uint8_t turbo_id, button_id, direction;
} KeyBindings;

static void note_action(const uint8_t *action, KeyBindings *seen)
{
    uint8_t type = action[0];
    unsigned key = action[1];
    if (type == ACTION_TURBO) {
        seen->turbo = true;
        if (key < GAMEPAD_KEYS)
            seen->turbo_id = key;
    } else if (type == ACTION_BUTTON) {
        seen->button = true;
        if (key < GAMEPAD_KEYS)
            seen->button_id = key;
    } else if (type == ACTION_LEFT_STICK || type == ACTION_RIGHT_STICK) {
        int8_t x = (int8_t)key, y = (int8_t)action[2];
        if (read_direction(type, x, y, &seen->direction))
            seen->stick = true;
        else
            seen->other = true;
    } else {
        seen->other = true;
    }
}

/* Each binding is the event it answers and then the action. */
static void note_activator(const uint8_t *activator, unsigned version, KeyBindings *seen)
{
    unsigned stride = action_size(version) + 1;
    unsigned actions = activator[1];
    for (unsigned i = 0; i < actions; ++i)
        note_action(activator + XMUL_ACTIVATOR + 1 + i * stride, seen);
    seen->found = true;
}

/* Turbo wins over a button, a button over a stick direction, and anything
 * else is reported without a target. */
static Binding summarize(const KeyBindings *seen, uint8_t *target)
{
    *target = UINT8_MAX;
    if (!seen->found)
        return BINDING_NONE;
    if (seen->turbo) {
        *target = seen->turbo_id;
        return BINDING_TURBO;
    }
    if (seen->button) {
        *target = seen->button_id;
        return BINDING_BUTTON;
    }
    if (seen->stick) {
        *target = seen->direction;
        return BINDING_STICK;
    }
    return seen->other ? BINDING_OTHER : BINDING_NONE;
}

/* Only the first layer is read. */
XmulError xmul_binding(const uint8_t *data, unsigned size, uint8_t source, Binding *binding,
                       uint8_t *target)
{
    if (!data || !binding || source >= KEY_COUNT)
        return XMUL_BAD_ARGUMENT;
    *binding = BINDING_NONE;
    if (target)
        *target = UINT8_MAX;

    const XmulHeader *xmul = xmul_open(data, size);
    if (!xmul)
        return XMUL_BAD_HEADER;
    if (!xmul_supported(xmul->version))
        return XMUL_UNSUPPORTED;
    if (!xmul->layers)
        return XMUL_OK;

    Cursor cursor = cursor_at(data + XMUL_LAYERS, size - XMUL_LAYERS);
    LayerHeader header;
    if (!take_layer(&cursor, &header))
        return XMUL_TRUNCATED;

    KeyBindings seen = {.turbo_id = UINT8_MAX, .button_id = UINT8_MAX, .direction = UINT8_MAX};
    for (uint16_t i = 0; i < header.activators; ++i) {
        const uint8_t *activator = take_activator(&cursor, xmul->version);
        if (!activator)
            return XMUL_TRUNCATED;
        if (activator[0] == source)
            note_activator(activator, xmul->version, &seen);
    }

    uint8_t found;
    *binding = summarize(&seen, &found);
    if (target)
        *target = found;
    return XMUL_OK;
}

/* The tags of the two grip motor curves, as load_curves() numbers them, and
 * the flag that turns such a curve on. */
enum { GRIP_LEFT_TAG = 8, GRIP_RIGHT_TAG = 9, GRIP_CURVE_ON = 1 };

XmulError xmul_set_grip(uint8_t *data, unsigned *size, unsigned limit, uint8_t level)
{
    return edit_curves(data, size, limit, GRIP_LEFT_TAG, GRIP_RIGHT_TAG, GRIP_CURVE_ON, level,
                       level);
}

XmulError xmul_set_button(uint8_t *data, unsigned *size, unsigned limit, uint8_t source,
                          uint8_t target, uint8_t flags)
{
    return edit_binding(data, size, limit, source, EDIT_BUTTON, target, flags);
}

XmulError xmul_set_turbo(uint8_t *data, unsigned *size, unsigned limit, uint8_t source,
                         uint8_t target)
{
    return edit_binding(data, size, limit, source, EDIT_TURBO, target, 0);
}

XmulError xmul_set_stick(uint8_t *data, unsigned *size, unsigned limit, uint8_t source,
                         uint8_t axis)
{
    return edit_binding(data, size, limit, source, EDIT_STICK, axis, 0);
}
