#include "layer.h"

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

static void first_release(ButtonState *button, uint8_t key)
{
    if (layer.keys[key].double_press)
        button->gesture = WAIT_SECOND;
    else
        button->gesture = SINGLE_TAP;
}

int update_gesture(const MappingConfig *config, ButtonState *button, uint8_t key, uint32_t time)
{
    if (!config || !button)
        return 0;
    int down = button->down;
    switch (button->gesture) {
    case GESTURE_IDLE:
        if (down) {
            button->gesture = FIRST_PRESS;
            button->since = time;
            break;
        }
        return 0;
    case FIRST_PRESS:
        if (down) {
            button->gesture = FIRST_DOWN;
            break;
        }
        first_release(button, key);
        break;
    case FIRST_DOWN:
        if (down) {
            /* This test uses a fixed threshold even if hold_ms differs. */
            if (layer.keys[key].long_press && time - button->since >= 300) {
                button->gesture = LONG_PRESS;
                break;
            }
            return 0;
        }
        first_release(button, key);
        break;
    case LONG_PRESS:
        button->gesture = LONG_DOWN;
        break;
    case LONG_DOWN:
        if (!down) {
            button->gesture = LONG_RELEASE;
            break;
        }
        return 0;
    case WAIT_SECOND: {
        /* The double-press window starts on the first press. */
        uint32_t deadline = button->since + config->double_ms;
        if (down) {
            button->gesture = DOUBLE_PRESS;
            button->since = time;
            break;
        }
        if ((int32_t)(time - deadline) >= 0) {
            button->gesture = SINGLE_TAP;
            return 1;
        }
        return 0;
    }
    case DOUBLE_PRESS:
        button->gesture = DOUBLE_DOWN;
        break;
    case DOUBLE_DOWN:
        if (!down) {
            button->gesture = DOUBLE_RELEASE;
            break;
        }
        return 0;
    case SINGLE_TAP:
    case LONG_RELEASE:
    case DOUBLE_RELEASE:
        button->gesture = GESTURE_IDLE;
        break;
    default:
        return 0;
    }
    return 1;
}

int update_buttons(const MappingConfig *config, MappingRuntime *rt, uint32_t time)
{
    if (!config || !rt)
        return 0;
    uint32_t mapped = layer.mapped;
    uint32_t mask = rt->buttons | rt->pending;
    int changed = 0;
    while (mask) {
        unsigned i = __builtin_ctz(mask);
        mask &= mask - 1;
        ButtonState *key = &rt->keys[i];
        if (!((mapped >> i) & 1) && !key->gesture && !key->edge && !key->latched) {
            if (!key->down)
                rt->pending &= ~(1u << i);
            continue;
        }
        int edge = update_edge(key, time);
        changed = edge ? edge : changed;
        const KeyFeatures *features = &layer.keys[i];
        if (features->gesture) {
            int gesture = update_gesture(config, key, i, time);
            changed = gesture ? gesture : changed;
        }
        if (features->toggle && key->edge == EDGE_PRESS)
            changed = 1;
        update_pending(rt, i, key);
    }
    return changed;
}
