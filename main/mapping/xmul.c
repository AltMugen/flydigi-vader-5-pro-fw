#include "xmul.h"
#include "runtime.h"
#include <errno.h>
#include <stdbool.h>

enum { BAD_HEADER = -1, UNSUPPORTED = -3, BAD_ARGUMENT = -5 };

static int compare_header(const uint8_t *data, unsigned size)
{
    return size < XMUL_LAYERS ? EMSGSIZE : memcmp(data, "XMUL", 4);
}

static int check_version(uint8_t version)
{
    return version < 5 || version > 10 ? UNSUPPORTED : 0;
}

static bool read_up(int y, uint8_t first, uint8_t *out)
{
    if (y > 0)
        *out = first;
    else
        return false;
    return true;
}

static bool is_left(int x, int y)
{
    if (x < 0)
        return y == 0;
    return false;
}

/* Axis actions store signed X and Y. Only a non-zero cardinal direction
 * counts as a stick binding. The two sticks occupy consecutive groups of four. */
static bool read_direction(uint8_t first, int x, int y, uint8_t *direction)
{
    if (x == 0 && read_up(y, first, direction))
        return true;
    if (is_left(x, y)) {
        *direction = first + 2;
        return true;
    }
    if (x == 0 && y < 0) {
        *direction = first + 1;
        return true;
    }
    if (x > 0 && y == 0) {
        *direction = first + 3;
        return true;
    }
    return false;
}

int xmul_binding(const uint8_t *data, unsigned size, uint8_t source, Binding *binding,
                 uint8_t *target)
{
    if (!data || !binding || source >= KEY_COUNT)
        return BAD_ARGUMENT;
    *binding = BINDING_NONE;
    if (target)
        *target = UINT8_MAX;

    if (compare_header(data, size))
        return BAD_HEADER;
    int status = check_version(data[4]);
    if (status)
        return status;
    if (!data[XMUL_GLOBAL]) {
        *binding = BINDING_NONE;
        return 0;
    }
    if (size < XMUL_MAPPINGS)
        return XMUL_TRUNCATED;

    uint8_t stride = action_size(data[4]) + 1;
    uint16_t count = read_u16(data + XMUL_LAYERS + 2);
    unsigned offset = XMUL_MAPPINGS;
    int8_t turbo = 0, button = 0, stick = 0, other = 0, found = 0;
    uint8_t turbo_id = UINT8_MAX, button_id = UINT8_MAX, direction = UINT8_MAX;

    for (uint16_t i = 0; i < count; ++i) {
        unsigned payload = offset + XMUL_ACTIVATOR;
        if (payload > size)
            return XMUL_TRUNCATED;

        const uint8_t *activator = data + offset;
        uint8_t id = activator[0];
        unsigned actions = activator[1];
        unsigned base = offset;
        offset += XMUL_ACTIVATOR + actions * stride;
        if (offset > size)
            return XMUL_TRUNCATED;

        if (id == source) {
            for (uint8_t j = 0; j < actions; ++j) {
                const uint8_t *action = data + base + XMUL_ACTIVATOR + 1 + j * stride;
                uint8_t type = action[0];
                unsigned key = action[1];
                if (type == ACTION_TURBO) {
                    turbo = 1;
                    if (key < 14)
                        turbo_id = key;
                } else if (type == ACTION_BUTTON) {
                    button = 1;
                    if (key < 14)
                        button_id = key;
                } else if (type == ACTION_LEFT_STICK || type == ACTION_RIGHT_STICK) {
                    int8_t x = (int8_t)key, y = (int8_t)action[2];
                    if (type == ACTION_LEFT_STICK) {
                        if (read_direction(0, x, y, &direction))
                            stick = 1;
                        else
                            other = 1;
                    } else {
                        if (read_direction(4, x, y, &direction))
                            stick = 1;
                        else
                            other = 1;
                    }
                } else {
                    other = 1;
                }
            }
            found = 1;
        }
    }

    /* Each class remembers its last valid ID, even across activators. */
    if (!found) {
        *binding = BINDING_NONE;
    } else if (turbo > 0) {
        *binding = BINDING_TURBO;
        if (target)
            *target = turbo_id;
    } else if (button) {
        *binding = BINDING_BUTTON;
        if (target)
            *target = button_id;
    } else if (stick) {
        *binding = BINDING_STICK;
        if (target)
            *target = direction;
    } else {
        *binding = other ? BINDING_OTHER : BINDING_NONE;
    }
    return 0;
}

int xmul_set_grip(uint8_t *data, unsigned *size, unsigned limit, uint8_t level)
{
    return edit_curves(data, size, limit, 8, 9, 1, level, level);
}

int xmul_set_button(uint8_t *data, unsigned *size, unsigned limit, uint8_t source, uint8_t target,
                    uint8_t flags)
{
    return edit_binding(data, size, limit, source, EDIT_BUTTON, target, flags);
}

int xmul_set_turbo(uint8_t *data, unsigned *size, unsigned limit, uint8_t source, uint8_t target)
{
    return edit_binding(data, size, limit, source, EDIT_TURBO, target, 0);
}

int xmul_set_stick(uint8_t *data, unsigned *size, unsigned limit, uint8_t source, uint8_t axis)
{
    return edit_binding(data, size, limit, source, EDIT_STICK, axis, 0);
}
