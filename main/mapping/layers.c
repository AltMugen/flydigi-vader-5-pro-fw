#include "mapping/layers.h"
#include "mapping/button_states.h"
#include "mapping/config.h"
#include "mapping/event_queue.h"
#include "mapping/held_actions.h"
#include "mapping/macros.h"
#include "mapping/runtime.h"
#include "mapping/tilt.h"
#include "mapping/turbo.h"
#include "mapping/zones.h"

/* MappingLayer.mode of a layer other than the base one: left when its key is
 * released, or when the key is pressed again. */
typedef enum { LAYER_HELD = 1, LAYER_TOGGLE = 2 } LayerMode;

/* This is the one stage that writes to the layer: a change expands another
 * one into it. */
static bool change_layer(MappingRuntime *rt, const MappingConfig *config, MappingLayer *layer,
                         uint8_t id, uint8_t source, bool held)
{
    if (id >= 4)
        return false;
    if (layer->id == id)
        return true;
    if (!select_layer(config, layer, id))
        return false;
    layer->id = id;
    layer->shift_key = source;
    layer->mode = held ? LAYER_HELD : LAYER_TOGGLE;
    if (source < KEY_COUNT)
        layer->mapped |= 1u << source;
    reset_buttons(rt, config);
    return true;
}

void reset_actions(MappingRuntime *rt, const MappingConfig *config, FrameResult *out,
                   bool keep_down)
{
    tilt_reset();
    reset_zones(&rt->zones);
    reset_macros(rt, config);
    clear_turbo(rt);
    clear_buttons(rt);
    /* NULL from the loader, which runs between frames. */
    if (out)
        clear_outputs(&out->extra);
    clear_outputs(&rt->outputs);
    memset(rt->key_refs, 0, sizeof rt->key_refs);
    memset(rt->modifier_refs, 0, sizeof rt->modifier_refs);
    rt->held = 0;
    rt->buttons = 0;
    rt->changed = 0;
    rt->pending = 0;
    for (int i = 0; i < KEY_COUNT; ++i) {
        ButtonState *key = &rt->keys[i];
        if (keep_down) {
            bool down = key->down;
            reset_button(key);
            key->down = down;
        } else {
            reset_button(key);
        }
    }
    reset_buttons(rt, config);
    clear_events(&rt->events);
}

static inline bool should_leave_layer(const MappingRuntime *rt, const MappingLayer *layer)
{
    if (!layer->id || layer->shift_key == KEY_COUNT)
        return false;
    Edge edge = layer->mode != LAYER_HELD ? EDGE_PRESS : EDGE_RELEASE;
    return button_edge(&rt->keys[layer->shift_key], edge);
}

static inline bool apply_layer_events(MappingRuntime *rt, const MappingConfig *config,
                                      MappingLayer *layer)
{
    const ActionQueue *queue = &rt->events;
    for (int i = 0;; ++i) {
        if (i >= queue->count)
            return false;
        const ActionEvent *event = &queue->items[i];
        if (event->type == EVENT_SHIFT || event->type == EVENT_LAYER) {
            if (event->code && event->code < 4 &&
                change_layer(rt, config, layer, event->code, event->source,
                             event->type == EVENT_SHIFT))
                return true;
        }
    }
}

bool switch_layer(MappingRuntime *rt, const MappingConfig *config, MappingLayer *layer,
                  FrameResult *out)
{
    bool changed = false;
    if (should_leave_layer(rt, layer))
        changed = change_layer(rt, config, layer, 0, KEY_COUNT, false);
    else if (!layer->id)
        changed = apply_layer_events(rt, config, layer);
    if (changed)
        reset_actions(rt, config, out, true);
    return changed;
}
