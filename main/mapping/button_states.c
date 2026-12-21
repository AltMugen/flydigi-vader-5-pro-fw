#include "mapping/button_states.h"

enum { LONG_PRESS_MS = 300 };

void reset_button(ButtonState *button)
{
    if (button)
        memset(button, 0, sizeof *button);
}

bool button_edge(const ButtonState *button, Edge edge)
{
    return button && button->edge == edge;
}

void reset_buttons(MappingRuntime *rt, const MappingConfig *config)
{
    if (!config || !rt)
        return;
    for (unsigned i = 0; i < KEY_COUNT; ++i) {
        rt->keys[i].since = 0;
        rt->keys[i].gesture = GESTURE_IDLE;
        rt->keys[i].edge = EDGE_IDLE;
        rt->keys[i].down = false;
    }
}

bool update_edge(ButtonState *button, uint32_t time)
{
    if (!button)
        return false;
    bool down = button->down;
    bool changed = false;
    switch (button->edge) {
        case EDGE_IDLE:
            if (!down)
                break;
            button->edge = EDGE_PRESS;
            button->since = time;
            changed = true;
            break;
        case EDGE_PRESS:
            if (down)
                button->edge = EDGE_DOWN;
            else
                button->edge = EDGE_RELEASE;
            return true;
        case EDGE_DOWN:
            if (down)
                break;
            button->edge = EDGE_RELEASE;
            changed = true;
            break;
        case EDGE_RELEASE:
            if (down) {
                button->edge = EDGE_PRESS;
                button->since = time;
            } else {
                button->edge = EDGE_IDLE;
            }
            return true;
        default:
            break;
    }
    return changed;
}

static void first_release(ButtonState *button, const KeyFeatures *features)
{
    if (features->double_press)
        button->gesture = WAIT_SECOND;
    else
        button->gesture = SINGLE_TAP;
}

/* Step the tap, long press and double press state of one key that the layer
 * binds a gesture to. True when the state has changed. */
static bool update_gesture(const MappingConfig *config, const KeyFeatures *features,
                           ButtonState *button, uint32_t time)
{
    if (!config || !button)
        return false;
    bool down = button->down;
    switch (button->gesture) {
        case GESTURE_IDLE:
            if (down) {
                button->gesture = FIRST_PRESS;
                button->since = time;
                break;
            }
            return false;
        case FIRST_PRESS:
            if (down) {
                button->gesture = FIRST_DOWN;
                break;
            }
            first_release(button, features);
            break;
        case FIRST_DOWN:
            if (down) {
                /* A fixed threshold: the hold_ms of the XMUL header is not read. */
                if (features->long_press && time - button->since >= LONG_PRESS_MS) {
                    button->gesture = LONG_PRESS;
                    break;
                }
                return false;
            }
            first_release(button, features);
            break;
        case LONG_PRESS:
            button->gesture = LONG_DOWN;
            break;
        case LONG_DOWN:
            if (!down) {
                button->gesture = LONG_RELEASE;
                break;
            }
            return false;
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
                return true;
            }
            return false;
        }
        case DOUBLE_PRESS:
            button->gesture = DOUBLE_DOWN;
            break;
        case DOUBLE_DOWN:
            if (!down) {
                button->gesture = DOUBLE_RELEASE;
                break;
            }
            return false;
        case SINGLE_TAP:
        case LONG_RELEASE:
        case DOUBLE_RELEASE:
            button->gesture = GESTURE_IDLE;
            break;
        default:
            return false;
    }
    return true;
}

bool update_buttons(MappingRuntime *rt, const MappingConfig *config, const MappingLayer *layer,
                    uint32_t time)
{
    if (!config || !rt)
        return false;
    uint32_t mapped = layer->mapped;
    uint32_t mask = rt->buttons | rt->pending;
    bool changed = false;
    while (mask) {
        unsigned i = __builtin_ctz(mask);
        mask &= mask - 1;
        ButtonState *key = &rt->keys[i];
        if (!((mapped >> i) & 1) && !key->gesture && !key->edge && !key->latched) {
            if (!key->down)
                rt->pending &= ~(1u << i);
            continue;
        }
        const KeyFeatures *features = &layer->keys[i];
        if (update_edge(key, time))
            changed = true;
        if (features->gesture && update_gesture(config, features, key, time))
            changed = true;
        if (features->toggle && key->edge == EDGE_PRESS)
            changed = true;
        update_pending(rt, i, key);
    }
    return changed;
}
