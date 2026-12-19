#include "layer.h"
#include "errors.h"
#include <stdbool.h>
#include <stdio.h>

MappingConfig mapping_config;
MappingLayer layer;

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
        printf(error_config_short, 16);
        return 0;
    }
    if (memcmp(data, "XMUL", 4)) {
        puts(error_magic);
        return 0;
    }
    uint8_t version = data[4];
    if (version < 5 || version > 10) {
        printf(error_version, version, 5, 10);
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

static inline uint8_t action_features(int type)
{
    uint8_t features = 0;
    if (__builtin_expect_with_probability(type == ACTION_BUTTON, 1, 0.01))
        features |= FEATURE_KEYS;
    /* Motion is also in the output range below. The separate test keeps
     * its short path in the first jump table. */
    if (__builtin_expect_with_probability(type == ACTION_MOTION, 1, 0.05))
        features |= FEATURE_OUTPUT;
    if (__builtin_expect(type == ACTION_KEY || type == ACTION_MOUSE ||
                         type == ACTION_MEDIA, 0))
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

/* The branch probabilities here reproduce the placement of the error
 * paths in the factory image. */
static inline int read_header(MappingConfig *config, const uint8_t *data,
                              uint32_t size, uint8_t *layers)
{
    if (size < 12) {
        puts(error_global_header);
        return 0;
    }
    memcpy(config->magic, data, sizeof config->magic);
    memcpy(&config->version, data + 4, sizeof config->version);
    config->slot_count = data[8];
    memcpy(config->options, data + 9, sizeof config->options);

    if (__builtin_expect_with_probability(size < 20, 1, 0.24)) {
        puts(error_policies);
        return 0;
    }
    config->hold_ms = read_u16(data + 12);
    config->double_ms = read_u16(data + 14);
    memcpy(config->policy, data + 16, sizeof config->policy);

    if (!config->slot_count) {
        puts(error_no_slots);
        return 0;
    }
    if (size < XMUL_LAYERS) {
        puts(error_slot_header);
        return 0;
    }
    *layers = data[XMUL_GLOBAL];
    return 1;
}

static inline int apply_config(MappingConfig *config)
{
    mapping_config = *config;
    int ok = rebuild_layer(0);
    if (!ok) {
        puts(error_default_index);
        return 0;
    }
    if (!layer.shift_key)
        layer.shift_key = KEY_COUNT;
    index_modifiers();
    reset_actions(config, &runtime, NULL, NULL, 0);
    reset_curves();
    return ok;
}

int load_mapping(MappingConfig *config, const uint8_t *data, uint32_t size)
{
    if (!config || !data) {
        puts(error_parameters);
        return 0;
    }
    if (!check_config(data, size))
        return 0;

    memset(config, 0, sizeof *config);
    memcpy(config->magic, "XMUL", sizeof config->magic);
    config->version = 3;
    config->slot_count = 1;
    config->hold_ms = 300;
    config->double_ms = 400;
    config->layer_count = 1;

    uint8_t layers;
    if (!__builtin_expect_with_probability(read_header(config, data, size, &layers), 1, 0.42))
        return 0;

    unsigned offset = XMUL_LAYERS;
    switch (layers) {
    case 0:
        puts(warn_no_layers);
        config->layer_count = 1;
        for (uint8_t i = 0; i < 4; ++i)
            config->layers[i] = NULL;
        config->address = (uintptr_t)data;
        config->size = offset;
        puts(msg_default_layer);
        break;
    default:
        config->layer_count = layers;
        if (__builtin_expect_with_probability(layers > 4, 1, 0.45)) {
            printf(error_layers, (unsigned)layers, 4);
            return 0;
        }
        config->address = (uintptr_t)data;

        for (uint8_t i = 0; i < layers; ++i) {
            config->layers[i] = data + offset;
            if (offset + XMUL_LAYER > size) {
                printf(error_layer_header, i);
                return 0;
            }

            uint8_t width = action_size(config->version);
            unsigned step_size = width + 3;
            uint16_t activators = data[offset + 2] | (data[offset + 3] << 8);
            uint16_t macros = data[offset + 4] | (data[offset + 5] << 8);
            offset += XMUL_LAYER;

            for (uint16_t j = 0; j < activators; ++j) {
                if (offset + XMUL_ACTIVATOR > size) {
                    printf(error_activator_header, j);
                    return 0;
                }
                uint8_t count = data[offset + 1];
                unsigned bytes = count * (width + 1);
                if (offset + XMUL_ACTIVATOR + bytes > size) {
                    printf(error_activator_count, j, count);
                    return 0;
                }
                offset += XMUL_ACTIVATOR + bytes;
            }

            for (uint16_t j = 0; j < macros; ++j) {
                if (offset + XMUL_MACRO > size) {
                    printf(error_macro_short, j);
                    return 0;
                }
                uint8_t count = data[offset + 4];
                if (offset + XMUL_MACRO + step_size * count > size) {
                    printf(error_action_short, j, (unsigned)count);
                    return 0;
                }
                offset += XMUL_MACRO + step_size * count;
            }

            if (config->version >= 7) {
                if (offset + 1 > size) {
                    puts(error_left_trigger_enable);
                    return 0;
                }
                if (data[offset++]) {
                    if (offset + 1 > size) {
                        puts(error_left_trigger_count);
                        return 0;
                    }
                    uint8_t count = data[offset++];
                    if (count > 0 && count <= 4) {
                        if (offset + count * (width + 2) > size) {
                            printf(error_left_trigger_zones, count);
                            return 0;
                        }
                        offset += count * (width + 2);
                    }
                }

                if (offset + 1 > size) {
                    puts(error_right_trigger_enable);
                    return 0;
                }
                if (data[offset++]) {
                    if (offset + 1 > size) {
                        puts(error_right_trigger_count);
                        return 0;
                    }
                    uint8_t count = data[offset++];
                    if (count > 0 && count <= 4) {
                        if (offset + count * (width + 2) > size) {
                            printf(error_right_trigger_zones, count);
                            return 0;
                        }
                        offset += count * (width + 2);
                    }
                }

                if (offset + 1 > size) {
                    puts(error_left_stick_enable);
                    return 0;
                }
                if (data[offset++]) {
                    size_t stick_size = 2 + 8 * step_size;
                    if (offset + stick_size > size) {
                        printf(error_left_stick_zones, stick_size);
                        return 0;
                    }
                    offset += stick_size;
                }

                if (offset + 1 > size) {
                    puts(error_right_stick_enable);
                    return 0;
                }
                if (data[offset++]) {
                    size_t stick_size = 2 + 8 * step_size;
                    if (offset + stick_size > size) {
                        printf(error_right_stick_zones, stick_size);
                        return 0;
                    }
                    offset += stick_size;
                }
            }
        }
        config->size = offset;
        break;
    }

    if (!__builtin_expect_with_probability(
            load_gyro_mappings(data, offset, size, config->version, config->layer_count), 1, 0.58))
        return 0;
    if (config->version >= 6 && offset < size) {
        if (!load_curves(data, offset, size) && config->version >= 10)
            return 0;
    }
    return apply_config(config);
}

int select_layer(uint8_t id)
{
    if (id >= mapping_config.layer_count) {
        printf(error_layer_id, id, mapping_config.layer_count - 1);
        return 0;
    }
    int ok = rebuild_layer(id);
    if (!ok) {
        printf(error_layer_index, id);
        return 0;
    }
    return ok;
}
