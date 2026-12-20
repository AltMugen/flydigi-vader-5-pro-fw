#include "mapping/layer_index.h"
#include <stdbool.h>

static inline bool consumes_key(const Activator *key)
{
    /* A modifier alone leaves the physical button visible to the game. */
    for (uint8_t j = 0; j < key->count; ++j) {
        uint8_t type = key->bindings[j].action.type;
        if (type != ACTION_SHIFT && type != ACTION_LAYER && type != ACTION_MOTION)
            return true;
    }
    return false;
}

void index_modifiers(MappingLayer *layer)
{
    layer->consumed = 0;
    for (int i = 0; i < KEY_COUNT; ++i)
        layer->keys[i].consumed = 0;

    for (unsigned i = 0; i < layer->activator_count; ++i) {
        const Activator *key = &layer->activators[i];
        if (consumes_key(key) && key->source < KEY_COUNT) {
            layer->keys[key->source].consumed = 1;
            layer->consumed |= 1u << key->source;
        }
    }
}

/* What a layer needs of the engine to carry out an action of this type. */
static uint8_t action_features(int type)
{
    switch (type) {
        case ACTION_BUTTON:
            return FEATURE_KEYS;
        case ACTION_TURBO:
            return FEATURE_TURBO;
        case ACTION_SHIFT:
        case ACTION_LAYER:
            return FEATURE_LAYERS;
        case ACTION_MACRO:
            return FEATURE_MACROS;
        case ACTION_KEY:
        case ACTION_MOUSE:
        case ACTION_MEDIA:
        case ACTION_MOVE:
        case ACTION_SCROLL:
        case ACTION_LEFT_STICK:
        case ACTION_RIGHT_STICK:
        case ACTION_LEFT_TRIGGER:
        case ACTION_RIGHT_TRIGGER:
        case ACTION_MOTION:
            return FEATURE_OUTPUT;
        default:
            return 0;
    }
}

static uint32_t action_kind(int type)
{
    switch (type) {
        case ACTION_BUTTON:
            return BINDS_BUTTON;
        case ACTION_KEY:
            return BINDS_KEY;
        case ACTION_MOUSE:
            return BINDS_MOUSE;
        case ACTION_MEDIA:
            return BINDS_MEDIA;
        case ACTION_TURBO:
            return BINDS_TURBO;
        case ACTION_SHIFT:
        case ACTION_LAYER:
            return BINDS_LAYER;
        case ACTION_MACRO:
            return BINDS_MACRO;
        case ACTION_MOVE:
        case ACTION_SCROLL:
            return BINDS_POINTER;
        case ACTION_LEFT_STICK:
        case ACTION_RIGHT_STICK:
            return BINDS_STICK;
        case ACTION_LEFT_TRIGGER:
        case ACTION_RIGHT_TRIGGER:
            return BINDS_TRIGGER;
        case ACTION_MOTION:
            return BINDS_MOTION;
        default:
            return 0;
    }
}

void index_layer(MappingLayer *layer, const Action *action)
{
    layer->actions |= action_kind(action->type);
    layer->features |= action_features(action->type);
}
