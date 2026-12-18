#include "layer.h"

void handle_edge(const MappingConfig *config, MappingRuntime *rt, const Activator *key,
                 ButtonState *state, ActionQueue *queue, uint16_t elapsed)
{
    if (button_edge(state, EDGE_PRESS)) {
        for (int i = 0; i < key->count; ++i) {
            const BindingAction *binding = &key->bindings[i];
            if (binding->when == ON_PRESS)
                activate_action(config, rt, &binding->action, queue, key->source, 1, elapsed);
        }
    }
    if (button_edge(state, EDGE_RELEASE)) {
        for (int i = 0; i < key->count; ++i) {
            const BindingAction *binding = &key->bindings[i];
            if (binding->when == ON_RELEASE)
                activate_action(config, rt, &binding->action, queue, key->source, 1, elapsed);
        }
    }
}

static const Action *find_binding(const Activator *key, uint8_t when)
{
    for (int i = 0; i < key->count; ++i) {
        if (key->bindings[i].when == when)
            return &key->bindings[i].action;
    }
    return NULL;
}

static void release_binding(const MappingConfig *config, MappingRuntime *rt,
                            const Activator *key, ActionQueue *queue, int when)
{
    const Action *action = find_binding(key, when);
    if (action)
        deactivate_action(config, rt, action, queue, key->source);
}

void handle_gesture(const MappingConfig *config, MappingRuntime *rt, const Activator *key,
                    ButtonState *state, ActionQueue *queue, uint16_t elapsed)
{
    const Action *action;
    uint8_t source = key->source;
    switch (state->gesture) {
    case SINGLE_TAP:
        action = find_binding(key, ON_TAP);
        if (action)
            activate_action(config, rt, action, queue, source, 1, elapsed);
        break;
    case LONG_PRESS:
        action = find_binding(key, ON_LONG_PRESS);
        if (action)
            activate_action(config, rt, action, queue, source, 0, elapsed);
        break;
    case LONG_RELEASE:
        release_binding(config, rt, key, queue, ON_LONG_PRESS);
        break;
    case DOUBLE_PRESS:
        action = find_binding(key, ON_DOUBLE_PRESS);
        if (action)
            activate_action(config, rt, action, queue, source, 0, elapsed);
        break;
    case DOUBLE_RELEASE:
        release_binding(config, rt, key, queue, ON_DOUBLE_PRESS);
        break;
    }
}

void handle_toggle(const MappingConfig *config, MappingRuntime *rt, const Activator *key,
                   ButtonState *state, ActionQueue *queue, uint16_t elapsed)
{
    if (!config || !rt || !key || !state || !queue)
        return;
    if (!button_edge(state, EDGE_PRESS))
        return;
    for (int i = 0; i < key->count; ++i) {
        const BindingAction *binding = &key->bindings[i];
        if (binding->when == ON_TOGGLE) {
            if (state->latched) {
                state->latched = 0;
                deactivate_action(config, rt, &binding->action, queue, key->source);
            } else {
                state->latched = 1;
                activate_action(config, rt, &binding->action, queue, key->source, 0, elapsed);
            }
        }
    }
}

void handle_hold(const MappingConfig *config, MappingRuntime *rt, const Activator *key,
                 ButtonState *state, ActionQueue *queue, uint16_t elapsed)
{
    if (!config || !rt || !key || !state || !queue)
        return;
    if (button_edge(state, EDGE_PRESS)) {
        for (int i = 0; i < key->count; ++i) {
            const BindingAction *binding = &key->bindings[i];
            if (binding->when == ON_HOLD)
                activate_action(config, rt, &binding->action, queue, key->source, 0, elapsed);
        }
    } else if (button_edge(state, EDGE_RELEASE)) {
        for (int i = 0; i < key->count; ++i) {
            const BindingAction *binding = &key->bindings[i];
            if (binding->when == ON_HOLD)
                deactivate_action(config, rt, &binding->action, queue, key->source);
        }
    }
}

static inline void update_pending(MappingRuntime *rt, uint8_t source, const ButtonState *state)
{
    if (!state->down && !(state->gesture || state->edge || state->latched))
        rt->pending &= ~(1u << source);
    else
        rt->pending |= (1u << source);
}

void execute_mappings(const MappingConfig *config, MappingRuntime *rt, const MappingInput *input,
                      ActionQueue *queue, uint16_t elapsed)
{
    if (!config || !rt || !input)
        return;
    const MappingLayer *current = active_layer(config, rt);
    if (!current)
        return;
    for (int i = 0; i < current->activator_count; ++i) {
        const Activator *key = &current->activators[i];
        uint8_t source = key->source;
        ButtonState *state = &rt->keys[source];
        if (!state->gesture && !state->edge && !state->down)
            continue;
        if (current->keys[source].hold)
            handle_hold(config, rt, key, state, queue, elapsed);
        if (current->keys[source].edge)
            handle_edge(config, rt, key, state, queue, elapsed);
        if (current->keys[source].gesture)
            handle_gesture(config, rt, key, state, queue, elapsed);
        if (current->keys[source].toggle)
            handle_toggle(config, rt, key, state, queue, elapsed);
        update_pending(rt, source, state);
    }
}
