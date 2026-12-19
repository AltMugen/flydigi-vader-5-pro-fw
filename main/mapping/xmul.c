#include "xmul.h"
#include "format.h"

int edit_curves(uint8_t *data, unsigned *size, unsigned limit, uint8_t left_id,
                uint8_t right_id, uint8_t field, uint8_t left, uint8_t right);
int edit_binding(uint8_t *data, unsigned *size, unsigned limit, uint8_t source,
                 uint8_t kind, uint8_t target, uint8_t flags);

enum { BAD_HEADER = -1, UNSUPPORTED = -3, BAD_ARGUMENT = -5 };

/* Axis actions store signed X and Y. Only a non-zero cardinal direction
 * counts as a stick binding. The two sticks occupy consecutive groups of four. */
#define READ_DIRECTION(first) do {                                             \
    if (x == 0 && y > 0) {                                                     \
        stick = 1;                                                             \
        direction = (first);                                                   \
    } else if (__builtin_expect_with_probability(x < 0, 1, 0.26) && y == 0) {  \
        stick = 1;                                                             \
        direction = (first) + 2;                                               \
    } else if (x == 0 && y < 0) {                                              \
        stick = 1;                                                             \
        direction = (first) + 1;                                               \
    } else if (x > 0 && y == 0) {                                              \
        stick = 1;                                                             \
        direction = (first) + 3;                                               \
    } else {                                                                   \
        other = 1;                                                             \
    }                                                                          \
} while (0)

int xmul_binding(const uint8_t *data, unsigned size, uint8_t source,
                 Binding *binding, uint8_t *target)
{
    if (!data || !binding || source >= 24)
        return BAD_ARGUMENT;
    *binding = BINDING_NONE;
    if (target)
        *target = UINT8_MAX;

    if (__builtin_expect_with_probability(size < XMUL_LAYERS, 1, 0.35) ||
        memcmp(data, "XMUL", 4))
        return BAD_HEADER;
    if (__builtin_expect_with_probability(data[4] < 5 || data[4] > 10, 1, 0.02))
        return UNSUPPORTED;
    if (!data[XMUL_GLOBAL]) {
        *binding = BINDING_NONE;
        return 0;
    }
    if (size < XMUL_MAPPINGS)
        return XMUL_TRUNCATED;

    uint8_t stride = data[4] >= 8 ? 5 : 4;
    uint16_t count = data[XMUL_LAYERS + 2] | (data[XMUL_LAYERS + 3] << 8);
    unsigned offset = XMUL_MAPPINGS;
    uint8_t turbo = 0, button = 0, stick = 0, other = 0, found = 0;
    uint8_t turbo_id = UINT8_MAX, button_id = UINT8_MAX, direction = UINT8_MAX;

    for (uint16_t i = 0; i < count; ++i) {
        unsigned payload = offset + XMUL_ACTIVATOR;
        if (payload > size)
            return XMUL_TRUNCATED;
        uint8_t id = data[offset];
        unsigned actions = data[offset + 1];
        unsigned base = offset;
        offset += XMUL_ACTIVATOR + actions * stride;
        if (offset > size)
            return XMUL_TRUNCATED;

        if (id == source) {
            for (uint8_t j = 0; j < actions; ++j) {
                const uint8_t *action = data + base + XMUL_ACTIVATOR + 1 + j * stride;
                uint8_t type = action[0];
                unsigned key = action[1];
                if (__builtin_expect_with_probability(type == ACTION_TURBO, 1, 0.39)) {
                    turbo = 1;
                    if (key < 14)
                        turbo_id = key;
                } else if (type == ACTION_BUTTON) {
                    button = 1;
                    if (key < 14)
                        button_id = key;
                } else if (type == ACTION_LEFT_STICK || type == ACTION_RIGHT_STICK) {
                    int8_t x = key, y = action[2];
                    if (__builtin_expect_with_probability(type == ACTION_LEFT_STICK, 1, 0.39))
                        READ_DIRECTION(0);
                    else
                        READ_DIRECTION(4);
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
    } else if (turbo) {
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


#undef READ_DIRECTION

int xmul_set_grip(uint8_t *data, unsigned *size, unsigned limit, uint8_t level)
{
    return edit_curves(data, size, limit, 8, 9, 1, level, level);
}

int xmul_set_button(uint8_t *data, unsigned *size, unsigned limit,
                    uint8_t source, uint8_t target, uint8_t flags)
{
    return edit_binding(data, size, limit, source, 0, target, flags);
}

int xmul_set_turbo(uint8_t *data, unsigned *size, unsigned limit, uint8_t source, uint8_t target)
{
    return edit_binding(data, size, limit, source, 1, target, 0);
}

int xmul_set_stick(uint8_t *data, unsigned *size, unsigned limit, uint8_t source, uint8_t axis)
{
    return edit_binding(data, size, limit, source, 2, axis, 0);
}
