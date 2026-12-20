#include "layer.h"

enum { LAYER_HELD = 1, LAYER_TOGGLE = 2 };

static int change_layer(const MappingConfig *config, MappingRuntime *rt, uint8_t id, uint8_t source,
                        _Bool held)
{
    if (!config || !rt || id >= 4)
        return 0;
    if (layer.id == id)
        return 1;
    if (!select_layer(id))
        return 0;
    layer.id = id;
    layer.shift_key = source;
    layer.mode = held ? LAYER_HELD : LAYER_TOGGLE;
    if (source < KEY_COUNT)
        layer.mapped |= 1u << source;
    reset_buttons(config, rt);
    return 1;
}

const MappingLayer *active_layer(const MappingConfig *config, const MappingRuntime *rt)
{
    return config && rt ? &layer : NULL;
}

void reset_actions(const MappingConfig *config, MappingRuntime *rt, MappingResult *out,
                   ActionQueue *queue, uint8_t keep_down)
{
    if (!config || !rt)
        return;
    reset_gyro_mapping();
    reset_zones(&rt->zones);
    reset_macros(config, rt);
    clear_turbo(rt);
    clear_buttons(rt);
    if (out)
        clear_result(out);
    clear_result(&rt->result);
    memset(rt->key_refs, 0, sizeof rt->key_refs);
    memset(rt->modifier_refs, 0, sizeof rt->modifier_refs);
    rt->held = 0;
    rt->buttons = 0;
    rt->changed = 0;
    rt->pending = 0;
    for (int i = 0; i < KEY_COUNT; ++i) {
        ButtonState *key = &rt->keys[i];
        if (keep_down) {
            uint8_t down = key->down;
            reset_button(key);
            key->down = down;
        } else {
            reset_button(key);
        }
    }
    reset_buttons(config, rt);
    if (queue)
        clear_events(queue);
    else
        clear_events(&rt->events);
}

static inline _Bool should_leave_layer(const MappingRuntime *rt)
{
    if (!layer.id || layer.shift_key == KEY_COUNT)
        return 0;
    uint8_t edge = layer.mode != LAYER_HELD ? EDGE_PRESS : EDGE_RELEASE;
    return button_edge(&rt->keys[layer.shift_key], edge);
}

static inline _Bool apply_layer_events(const MappingConfig *config, MappingRuntime *rt,
                                       ActionQueue *queue)
{
    for (int i = 0;; ++i) {
        if (i >= queue->count)
            return 0;
        const ActionEvent *event = &queue->items[i];
        if (event->type == EVENT_SHIFT || event->type == EVENT_LAYER) {
            if (event->code && event->code < 4 &&
                change_layer(config, rt, event->code, event->source, event->type == EVENT_SHIFT))
                return 1;
        }
    }
}

int switch_layer(const MappingConfig *config, MappingRuntime *rt, ActionQueue *queue,
                 const MappingInput *input, MappingResult *out)
{
    int changed = 0;
    if (should_leave_layer(rt))
        changed = change_layer(config, rt, 0, KEY_COUNT, 0);
    else if (!layer.id)
        changed = apply_layer_events(config, rt, queue);
    if (changed)
        reset_actions(config, rt, out, queue, 1);
    return changed;
}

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

static void release_binding(const MappingConfig *config, MappingRuntime *rt, const Activator *key,
                            ActionQueue *queue, int when)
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
        default:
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
