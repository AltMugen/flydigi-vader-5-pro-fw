#include "runtime.h"

/* Analog triggers have separate press and release thresholds. */
static _Bool left_down, right_down;

static inline _Bool trigger_down(uint16_t value, _Bool *down)
{
    if (value >= 560)
        *down = 1;
    else if (value <= 464)
        *down = 0;
    return *down;
}

_Bool button_down(const MappingInput *input, uint8_t key)
{
    if (!input)
        return 0;
    if (key < DIGITAL_KEYS)
        return (input->buttons >> key) & 1;
    if (key == PAD_LT)
        return trigger_down(input->lt, &left_down);
    if (key == PAD_RT)
        return trigger_down(input->rt, &right_down);
    return 0;
}

uint32_t button_mask(const MappingInput *input)
{
    if (!input)
        return 0;
    uint32_t mask = input->buttons & ((1u << DIGITAL_KEYS) - 1);
    if (trigger_down(input->lt, &left_down))
        mask |= 1u << PAD_LT;
    if (trigger_down(input->rt, &right_down))
        mask |= 1u << PAD_RT;
    return mask;
}

void runtime_init(MappingRuntime *rt)
{
    if (rt)
        runtime_clear(rt);
}

void runtime_reset(MappingRuntime *rt)
{
    reset_gyro_mapping();
    clear_events(&rt->events);
    rt->held = 0;
    rt->buttons = 0;
    rt->changed = 0;
    for (unsigned i = 0; i < KEY_COUNT; ++i) {
        reset_button(&rt->keys[i]);
        rt->keys[i].down = 0;
        rt->holds[i] = 0;
    }
    memset(rt->key_refs, 0, sizeof rt->key_refs);
    memset(rt->modifier_refs, 0, sizeof rt->modifier_refs);
    rt->mouse_x = 0;
    rt->mouse_y = 0;
    reset_zones(&rt->zones);
}
