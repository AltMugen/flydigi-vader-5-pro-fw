#include "xmul.h"

int edit_curves(uint8_t *data, unsigned *size, unsigned limit, uint8_t left_id,
                uint8_t right_id, uint8_t field, uint8_t left, uint8_t right);
int edit_binding(uint8_t *data, unsigned *size, unsigned limit, uint8_t source,
                 uint8_t kind, uint8_t target, uint8_t flags);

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
