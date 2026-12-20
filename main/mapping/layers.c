#include "mapping/layers.h"
#include "mapping/actions.h"
#include "mapping/buttons.h"
#include "mapping/config.h"
#include "mapping/events.h"
#include "mapping/macros.h"
#include "mapping/runtime.h"
#include "mapping/tilt.h"
#include "mapping/turbo.h"
#include "mapping/zones.h"

/* MappingLayer.mode of a layer other than the base one: left when its key is
 * released, or when the key is pressed again. */
typedef enum { LAYER_HELD = 1, LAYER_TOGGLE = 2 } LayerMode;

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
