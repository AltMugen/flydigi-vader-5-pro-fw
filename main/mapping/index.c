#include "layer.h"
#include <stdbool.h>
#include <stdio.h>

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

void index_modifiers(void)
{
    layer.consumed = 0;
    for (int i = 0; i < KEY_COUNT; ++i)
        layer.keys[i].consumed = 0;

    for (unsigned i = 0; i < layer.activator_count; ++i) {
        const Activator *key = &layer.activators[i];
        if (consumes_key(key) && key->source < KEY_COUNT) {
            layer.keys[key->source].consumed = 1;
            /* Keep the mask update alongside the per-key flag in each iteration. */
            uint32_t current;
            memcpy(&current, &layer.consumed, sizeof current);
            uint32_t bit = 1u << key->source;
            layer.consumed = bit | current;
        }
    }
}

int check_config(const uint8_t *data, uint32_t size)
{
    if (size < 16) {
        printf("Error: Binary config too short (need at least %d bytes)\n", 16);
        return 0;
    }
    if (memcmp(data, "XMUL", 4)) {
        puts("Error: Invalid magic number");
        return 0;
    }
    uint8_t version = data[4];
    if (version < 5 || version > 10) {
        printf("Error: Unsupported version %d (expected %d..%d)\n", version, 5, 10);
        return 0;
    }
    if (version == 10) {
        if (data[5] || data[6] || data[7])
            return 0;
        return validate_actions(data, size);
    }
    return 1;
}

static uint8_t next_trigger;
static TriggerZone trigger_zones[32][4];

const TriggerZone *index_triggers(const uint8_t *data, uint8_t count, uint8_t width)
{
    if (!count || count > 4)
        return NULL;
    TriggerZone *zones = trigger_zones[next_trigger++ % 32];
    memset(zones, 0, sizeof trigger_zones[0]);
    uint8_t stride = width + 2;
    for (int i = 0; i < count; ++i) {
        zones[i].low = data[0];
        zones[i].high = data[1];
        memset(&zones[i].action, 0, sizeof zones[i].action);
        memcpy(&zones[i].action, data + 2, width);
        data += stride;
    }
    return zones;
}

static int button_action_mask(int type)
{
    if (type == ACTION_BUTTON)
        return ~0;
    return 0;
}

static uint8_t motion_flags(int type)
{
    if (type == ACTION_MOTION)
        return FEATURE_OUTPUT;
    return 0;
}

static int hid_mask(int type)
{
    return (type >= ACTION_KEY && type <= ACTION_MEDIA) ? ~0 : 0;
}

static inline uint8_t action_features(int type)
{
    uint8_t features = button_action_mask(type) & FEATURE_KEYS;
    /* Motion produces host output and belongs to the continuous actions below. */
    features |= motion_flags(type);
    if (hid_mask(type))
        features |= FEATURE_OUTPUT;

    switch (type) {
    case ACTION_TURBO:
        features |= FEATURE_TURBO;
        break;
    case ACTION_SHIFT:
    case ACTION_LAYER:
        features |= FEATURE_LAYERS;
        break;
    case ACTION_MACRO:
        features |= FEATURE_MACROS;
        break;
    case ACTION_MOVE:
    case ACTION_SCROLL:
    case ACTION_LEFT_STICK:
    case ACTION_RIGHT_STICK:
    case ACTION_LEFT_TRIGGER:
    case ACTION_RIGHT_TRIGGER:
    case ACTION_MOTION:
        features |= FEATURE_OUTPUT;
        break;
    }
    return features;
}

void index_layer(const Action *action)
{
    /* One common exit accumulates the engine features. Keep motion after
     * it so GCC shares its mask store with the other output actions. */
    switch (action->type) {
    case ACTION_BUTTON:
        layer.actions |= 1u << 0;
        goto update_features;
    case ACTION_KEY:
        layer.actions |= 1u << 1;
        goto update_features;
    case ACTION_MOUSE:
        layer.actions |= 1u << 2;
        goto update_features;
    case ACTION_MEDIA:
        layer.actions |= 1u << 3;
        goto update_features;
    case ACTION_TURBO:
        layer.actions |= 1u << 4;
        goto update_features;
    case ACTION_SHIFT:
    case ACTION_LAYER:
        layer.actions |= 1u << 5;
        goto update_features;
    case ACTION_MACRO:
        layer.actions |= 1u << 6;
        goto update_features;
    case ACTION_MOVE:
    case ACTION_SCROLL:
        layer.actions |= 1u << 7;
        goto update_features;
    case ACTION_LEFT_STICK:
    case ACTION_RIGHT_STICK:
        layer.actions |= 1u << 8;
        goto update_features;
    case ACTION_LEFT_TRIGGER:
    case ACTION_RIGHT_TRIGGER:
        layer.actions |= 1u << 9;
        /* fall through */
    default:
    update_features:
        layer.features |= action_features(action->type);
        break;
    case ACTION_MOTION:
        layer.actions |= 1u << 10;
        goto update_features;
    }
}

void clear_layer(void)
{
    memset(&layer, 0, sizeof layer);
    layer.shift_key = KEY_COUNT;
    memset(layer.activators, 0, sizeof layer.activators);
    memset(layer.macros, 0, sizeof layer.macros);
    memset(layer.macro_index, 0, sizeof layer.macro_index);
    for (int i = 0; i < KEY_COUNT; ++i) {
        layer.keys[i].flags = 0;
        layer.keys[i].consumed = 0;
    }
}
