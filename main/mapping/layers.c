#include "layer.h"

enum { LAYER_HELD = 1, LAYER_TOGGLE = 2 };

int change_layer(const MappingConfig *config, MappingRuntime *rt,
                 uint8_t id, uint8_t source, _Bool held)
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
