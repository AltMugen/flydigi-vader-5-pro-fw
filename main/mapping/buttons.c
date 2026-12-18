#include "runtime.h"

static uint8_t left_down, right_down;

static inline uint8_t trigger_down(uint16_t value, uint8_t *down)
{
    if (value >= 560)
        *down = 1;
    else if (value <= 464)
        *down = 0;
    return *down;
}

uint8_t button_down(const MappingInput *input, uint8_t key)
{
    if (!input)
        return 0;
    if (key < DIGITAL_KEYS)
        return (input->buttons >> key) & 1;
    if (key == KEY_LT)
        return trigger_down(input->lt, &left_down);
    if (key == KEY_RT)
        return trigger_down(input->rt, &right_down);
    return 0;
}

uint32_t button_mask(const MappingInput *input)
{
    if (!input)
        return 0;
    uint32_t mask = input->buttons & ((1u << DIGITAL_KEYS) - 1);
    if (trigger_down(input->lt, &left_down))
        mask |= 1u << KEY_LT;
    if (trigger_down(input->rt, &right_down))
        mask |= 1u << KEY_RT;
    return mask;
}

void runtime_init(MappingRuntime *rt)
{
    if (rt)
        runtime_clear(rt);
}

void reset_button(ButtonState *button)
{
    if (button)
        memset(button, 0, sizeof *button);
}

uint8_t button_edge(const ButtonState *button, uint8_t edge)
{
    return button && button->edge == edge;
}

void reset_buttons(const MappingConfig *config, MappingRuntime *rt)
{
    if (!config || !rt)
        return;
    for (unsigned i = 0; i < KEY_COUNT; ++i) {
        rt->keys[i].since = 0;
        rt->keys[i].gesture = GESTURE_IDLE;
        rt->keys[i].edge = EDGE_IDLE;
        rt->keys[i].down = 0;
    }
}

int update_edge(ButtonState *button, uint32_t time)
{
    if (!button)
        return 0;
    int down = button->down;
    uint8_t changed = 0;
    switch (button->edge) {
    case EDGE_IDLE:
        if (!down)
            break;
        button->edge = EDGE_PRESS;
        button->since = time;
        changed = 1;
        break;
    case EDGE_PRESS:
        if (down)
            button->edge = EDGE_DOWN;
        else
            button->edge = EDGE_RELEASE;
        return 1;
    case EDGE_DOWN:
        if (down)
            break;
        button->edge = EDGE_RELEASE;
        changed = 1;
        break;
    case EDGE_RELEASE:
        if (down) {
            button->edge = EDGE_PRESS;
            button->since = time;
        } else {
            button->edge = EDGE_IDLE;
        }
        return 1;
    default:
        break;
    }
    return changed;
}
