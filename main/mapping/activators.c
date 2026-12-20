#include "mapping/activators.h"
#include "mapping/activation.h"
#include "mapping/button_states.h"

void handle_edge(MappingRuntime *rt, const MappingConfig *config, const Activator *key,
                 ButtonState *state, uint16_t elapsed)
{
    if (button_edge(state, EDGE_PRESS)) {
        for (int i = 0; i < key->count; ++i) {
            const BindingAction *binding = &key->bindings[i];
            if (binding->when == ON_PRESS)
                activate_action(rt, config, &binding->action, key->source, true, elapsed);
        }
    }
    if (button_edge(state, EDGE_RELEASE)) {
        for (int i = 0; i < key->count; ++i) {
            const BindingAction *binding = &key->bindings[i];
            if (binding->when == ON_RELEASE)
                activate_action(rt, config, &binding->action, key->source, true, elapsed);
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

static void release_binding(MappingRuntime *rt, const MappingConfig *config, const Activator *key,
                            uint8_t when)
{
    const Action *action = find_binding(key, when);
    if (action)
        deactivate_action(rt, config, action, key->source);
}

void handle_gesture(MappingRuntime *rt, const MappingConfig *config, const Activator *key,
                    ButtonState *state, uint16_t elapsed)
{
    const Action *action;
    uint8_t source = key->source;
    switch (state->gesture) {
        case SINGLE_TAP:
            action = find_binding(key, ON_TAP);
            if (action)
                activate_action(rt, config, action, source, true, elapsed);
            break;
        case LONG_PRESS:
            action = find_binding(key, ON_LONG_PRESS);
            if (action)
                activate_action(rt, config, action, source, false, elapsed);
            break;
        case LONG_RELEASE:
            release_binding(rt, config, key, ON_LONG_PRESS);
            break;
        case DOUBLE_PRESS:
            action = find_binding(key, ON_DOUBLE_PRESS);
            if (action)
                activate_action(rt, config, action, source, false, elapsed);
            break;
        case DOUBLE_RELEASE:
            release_binding(rt, config, key, ON_DOUBLE_PRESS);
            break;
        default:
            break;
    }
}

void handle_toggle(MappingRuntime *rt, const MappingConfig *config, const Activator *key,
                   ButtonState *state, uint16_t elapsed)
{
    if (!config || !rt || !key || !state)
        return;
    if (!button_edge(state, EDGE_PRESS))
        return;
    for (int i = 0; i < key->count; ++i) {
        const BindingAction *binding = &key->bindings[i];
        if (binding->when == ON_TOGGLE) {
            if (state->latched) {
                state->latched = false;
                deactivate_action(rt, config, &binding->action, key->source);
            } else {
                state->latched = true;
                activate_action(rt, config, &binding->action, key->source, false, elapsed);
            }
        }
    }
}

void handle_hold(MappingRuntime *rt, const MappingConfig *config, const Activator *key,
                 ButtonState *state, uint16_t elapsed)
{
    if (!config || !rt || !key || !state)
        return;
    if (button_edge(state, EDGE_PRESS)) {
        for (int i = 0; i < key->count; ++i) {
            const BindingAction *binding = &key->bindings[i];
            if (binding->when == ON_HOLD)
                activate_action(rt, config, &binding->action, key->source, false, elapsed);
        }
    } else if (button_edge(state, EDGE_RELEASE)) {
        for (int i = 0; i < key->count; ++i) {
            const BindingAction *binding = &key->bindings[i];
            if (binding->when == ON_HOLD)
                deactivate_action(rt, config, &binding->action, key->source);
        }
    }
}

void execute_mappings(MappingRuntime *rt, const MappingConfig *config, const MappingLayer *layer,
                      const MappingInput *input, uint16_t elapsed)
{
    if (!config || !rt || !input || !layer)
        return;
    for (int i = 0; i < layer->activator_count; ++i) {
        const Activator *key = &layer->activators[i];
        uint8_t source = key->source;
        ButtonState *state = &rt->keys[source];
        if (!state->gesture && !state->edge && !state->down)
            continue;
        if (layer->keys[source].hold)
            handle_hold(rt, config, key, state, elapsed);
        if (layer->keys[source].edge)
            handle_edge(rt, config, key, state, elapsed);
        if (layer->keys[source].gesture)
            handle_gesture(rt, config, key, state, elapsed);
        if (layer->keys[source].toggle)
            handle_toggle(rt, config, key, state, elapsed);
        update_pending(rt, source, state);
    }
}
