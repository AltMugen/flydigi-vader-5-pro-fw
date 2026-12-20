#include "layer.h"
#include "curves.h"
#include <stdbool.h>
#include <stdio.h>

MappingConfig mapping_config;
MappingLayer layer;

static uint8_t next_left;
static StickZones left_zones[16];
static uint8_t next_right;
static StickZones right_zones[16];

/* The loader keeps the original blob for as long as the slot is active. */
#define CONFIG_END ((const uint8_t *)(mapping_config.size + mapping_config.address))

static uint16_t read_le16(const uint8_t *src)
{
    return src[0] | (uint16_t)src[1] << 8;
}

static bool have_byte(const uint8_t *data, unsigned pos, const uint8_t *end)
{
    return data + pos + 1 <= end;
}

static void read_bindings(Activator *key, const uint8_t *data, unsigned pos, uint8_t width,
                          uint8_t binding_size)
{
    key->source = data[pos];
    key->count = data[pos + 1];

    for (uint8_t j = 0; j < key->count && j < 5; ++j) {
        BindingAction *binding = &key->bindings[j];
        unsigned index = pos + XMUL_ACTIVATOR + j * binding_size;
        const uint8_t *src = (const uint8_t *)((uintptr_t)data + index);
        binding->when = *src;
        memset(&binding->action, 0, sizeof binding->action);
        memcpy(&binding->action, src + 1, width);
    }
    for (uint8_t j = key->count; j < 5; ++j) {
        key->bindings[j].when = 0;
        memset(&key->bindings[j].action, 0, sizeof(Action));
    }
}

static inline void read_stick(StickZones *stick, uint8_t mode, uint8_t count, const uint8_t *data,
                              unsigned base, unsigned width, unsigned stride)
{
    stick->mode = mode;
    stick->count = count;
    if (!count)
        return;

    unsigned i = 0;
    uintptr_t cursor = (uintptr_t)data + base + 3;
    do {
        const uint8_t *record = (const uint8_t *)cursor;
        StickZone *zone = &stick->zones[i];
        zone->low = record[0];
        zone->high = record[1];
        zone->sector = record[2];
        memset(&zone->action, 0, sizeof zone->action);
        memcpy(&zone->action, record + 3, width);
        cursor += stride;
    } while (++i < count);
}

static void mark_event(uint8_t when, uint8_t source, uint32_t bit)
{
    switch (when) {
        case ON_HOLD:
            layer.hold |= bit;
            layer.features |= FEATURE_KEYS;
            layer.keys[source].hold = 1;
            break;
        case ON_PRESS:
        case ON_RELEASE:
            layer.edge |= bit;
            layer.features |= FEATURE_KEYS;
            layer.keys[source].edge = 1;
            break;
        case ON_TAP:
        case ON_LONG_PRESS:
        case ON_DOUBLE_PRESS:
            layer.gesture |= bit;
            layer.features |= FEATURE_KEYS | FEATURE_GESTURES;
            layer.keys[source].gesture = 1;
            if (when == ON_LONG_PRESS)
                layer.keys[source].long_press = 1;
            else if (when == ON_DOUBLE_PRESS)
                layer.keys[source].double_press = 1;
            break;
        case ON_TOGGLE:
            layer.toggle |= bit;
            layer.features |= FEATURE_KEYS;
            layer.keys[source].toggle = 1;
            break;
        default:
            break;
    }
}

static void index_zones(void)
{
    if (layer.lt_enabled && layer.lt && layer.lt_count) {
        layer.features |= FEATURE_TRIGGERS;
        for (uint8_t i = 0; i < layer.lt_count; ++i)
            index_layer(&layer.lt[i].action);
    }
    if (layer.rt_enabled && layer.rt && layer.rt_count) {
        layer.features |= FEATURE_TRIGGERS;
        for (uint8_t i = 0; i < layer.rt_count; ++i)
            index_layer(&layer.rt[i].action);
    }
    if (layer.left_enabled && layer.left && layer.left->count) {
        layer.features |= FEATURE_STICKS;
        for (uint8_t i = 0; i < layer.left->count && i < 8; ++i)
            index_layer(&layer.left->zones[i].action);
    }
    if (layer.right_enabled && layer.right && layer.right->count) {
        layer.features |= FEATURE_STICKS;
        for (uint8_t i = 0; i < layer.right->count && i < 8; ++i)
            index_layer(&layer.right->zones[i].action);
    }
}

static void reset_index(void)
{
    layer.mapped = 0;
    layer.consumed = 0;
    memset(layer.keys, 0, sizeof layer.keys);
    layer.lt_enabled = 0;
    layer.lt = NULL;
    layer.lt_count = 0;
    layer.rt_enabled = 0;
    layer.rt = NULL;
    layer.rt_count = 0;
    layer.left_enabled = 0;
    layer.left = NULL;
    layer.right_enabled = 0;
    layer.right = NULL;

    layer.hold = 0;
    layer.edge = 0;
    layer.gesture = 0;
    layer.toggle = 0;
    layer.special = 0;
    layer.actions = 0;
    layer.features = 0;
}

static int check_macro_size(const uint8_t *next, const uint8_t *end)
{
    return next <= end ? 0 : -1;
}

static bool trigger_enabled(uint8_t flag)
{
    if (flag)
        return true;
    return false;
}

static bool fits_layer(const uint8_t *next, const uint8_t *end)
{
    if (next > end)
        return false;
    return true;
}

static Activator *first_activator(void)
{
    if (!layer.activator_count)
        return NULL;

    return layer.activators;
}

static unsigned read_keys(const uint8_t *data, unsigned pos, unsigned width, unsigned binding_size)
{
    for (uint16_t i = 0; i < layer.activator_count && i < XMUL_MAX_ACTIVATORS; ++i) {
        Activator *key = &layer.activators[i];
        read_bindings(key, data, pos, width, binding_size);
        pos += XMUL_ACTIVATOR + key->count * binding_size;
    }
    return pos;
}

static bool has_zones(uint8_t version)
{
    if (version < 7)
        return false;
    return true;
}

/* Only one layer is expanded at a time. Changing layers replays the slot
 * from the addresses collected by load_mapping(). */
static int rebuild_layer(uint8_t id)
{
    if (id >= mapping_config.layer_count) {
        printf("Error: Layer ID %u exceeds maximum %u\n", id, mapping_config.layer_count - 1);
        return 0;
    }

    const uint8_t *data = mapping_config.layers[id];
    if (!data) {
        clear_layer();
        printf("Initialized empty layer %u (no layer data in binary).\n", id);
    } else if (data + XMUL_LAYER > CONFIG_END) {
        printf("Error: Layer %u data exceeds config size\n", id);
        return 0;
    } else {
        layer.id = data[0];
        layer.mode = data[1];
        layer.activator_count = data[2] | ((uint16_t)data[3] << 8);
        layer.macro_count = data[4] | ((uint16_t)data[5] << 8);

        /* XMUL 8 adds the fourth action byte. Step and stick zone records
         * both carry three more bytes than the action itself. */
        unsigned width = action_size(mapping_config.version);
        unsigned binding_size = width + 1;
        uint8_t stride = binding_size + 2;
        reset_index();

        unsigned pos = XMUL_LAYER;
        if (first_activator()) {
            if (layer.activator_count > XMUL_MAX_ACTIVATORS) {
                printf("[WARNING] activator_count (%d) exceeds "
                       "MAX_ACTIVATOR_MAPPINGS_PER_LAYER (%d), truncating to %d\n",
                       layer.activator_count, XMUL_MAX_ACTIVATORS, XMUL_MAX_ACTIVATORS);
                layer.activator_count = XMUL_MAX_ACTIVATORS;
            }

            pos = read_keys(data, pos, width, binding_size);
            for (uint16_t i = 0; i < layer.activator_count && i < XMUL_MAX_ACTIVATORS; ++i) {
                const Activator *key = &layer.activators[i];
                unsigned source = key->source;
                if (source < KEY_COUNT) {
                    uint32_t bit = 1u << source;
                    layer.mapped |= bit;
                    for (uint8_t j = 0; j < key->count; ++j) {
                        const BindingAction *binding = &key->bindings[j];
                        uint8_t when = binding->when;
                        index_layer(&binding->action);
                        switch (binding->action.type) {
                            case ACTION_KEY:
                            case ACTION_MOUSE:
                            case ACTION_MEDIA:
                            case ACTION_TURBO:
                            case ACTION_SHIFT:
                            case ACTION_LAYER:
                            case ACTION_MACRO:
                            case ACTION_MOVE:
                            case ACTION_SCROLL:
                            case ACTION_LEFT_STICK:
                            case ACTION_RIGHT_STICK:
                            case ACTION_LEFT_TRIGGER:
                            case ACTION_RIGHT_TRIGGER:
                            case ACTION_MOTION:
                                layer.special |= bit;
                                break;
                            default:
                                break;
                        }
                        mark_event(when, source, bit);
                    }
                }
            }

            for (uint16_t i = layer.activator_count; i < XMUL_MAX_ACTIVATORS; ++i)
                memset(&layer.activators[i], 0, sizeof(Activator));
        } else {
            memset(layer.activators, 0, sizeof layer.activators);
        }

        if (layer.macro_count) {
            const uint8_t *end = CONFIG_END;
            uint16_t i = 0;
            do {
                if (check_macro_size(data + pos + XMUL_MACRO, end) < 0) {
                    printf("Error: Insufficient data for macro %u header\n", i);
                    return 0;
                }

                Macro *macro = &layer.macros[i];
                memset(macro, 0, sizeof *macro);
                const uint8_t *header = data + pos;
                macro->id = header[0];
                macro->mode = header[1];
                macro->interval = read_le16(header + 2);
                uint8_t count = header[4];
                macro->count = count;
                macro->flags = header[5];
                if (count > 32) {
                    printf("Error: Macro %u has too many actions (%u > %u)\n", i, count, 32);
                    return 0;
                }
                if (check_macro_size(data + pos + XMUL_MACRO + stride * count, end) < 0) {
                    printf("Error: Insufficient data for macro %u actions\n", i);
                    return 0;
                }

                layer.features |= FEATURE_MACROS;
                layer.actions |= 1u << 6;
                for (uint8_t j = 0; j < count; ++j) {
                    const uint8_t *record = header + XMUL_MACRO + j * stride;
                    macro->steps[j].event = record[0];
                    memset(&macro->steps[j].action, 0, sizeof macro->steps[j].action);
                    memcpy(&macro->steps[j].action, record + 1, width);
                    macro->steps[j].time = read_le16(record + binding_size);
                    index_layer(&macro->steps[j].action);
                    count = macro->count;
                }
                layer.macro_index[i] = macro;
                pos += XMUL_MACRO + macro->count * stride;
            } while (++i < layer.macro_count && i < 16);
            for (uint16_t i = layer.macro_count; i < 16; ++i) {
                memset(&layer.macros[i], 0, sizeof(Macro));
                layer.macro_index[i] = NULL;
            }
        } else {
            memset(layer.macros, 0, sizeof layer.macros);
            memset((void *)layer.macro_index, 0, sizeof layer.macro_index);
        }

        /* The zone section was added in XMUL 7. */
        if (has_zones(mapping_config.version)) {
            const uint8_t *end = CONFIG_END;
            if (data + pos + 1 <= end) {
                layer.lt_enabled = data[pos++];
                if (layer.lt_enabled && have_byte(data, pos, end)) {
                    uint8_t count = data[pos++];
                    if (count && count <= 4) {
                        unsigned bytes = count * (action_size(mapping_config.version) + 2);
                        if (data + pos + bytes <= end) {
                            layer.lt = index_triggers(data + pos, count, width);
                            layer.lt_count = count;
                            pos += bytes;
                        }
                    }
                }
            }

            end = CONFIG_END;
            if (data + pos + 1 <= end) {
                layer.rt_enabled = data[pos++];
                if (trigger_enabled(layer.rt_enabled) && fits_layer(data + pos + 1, end)) {
                    uint8_t count = data[pos++];
                    if (count && count <= 4) {
                        unsigned bytes = count * (action_size(mapping_config.version) + 2);
                        if (data + pos + bytes <= end) {
                            layer.rt = index_triggers(data + pos, count, width);
                            layer.rt_count = count;
                            pos += bytes;
                        }
                    }
                }
            }

            /* Sticks reserve space for all eight zones, even if the active
             * count is smaller. Triggers above use variable-length records. */
            end = CONFIG_END;
            if (data + pos + 1 <= end) {
                unsigned base = pos;
                layer.left_enabled = data[pos++];
                if (layer.left_enabled) {
                    unsigned bytes =
                        mapping_config.version >= 8 ? sizeof(StickZones) : sizeof(StickZones) - 8;
                    if (fits_layer(data + pos + bytes, end)) {
                        uint8_t mode = data[pos];
                        uint8_t count = data[pos + 1];
                        if (count <= 8) {
                            StickZones *stick = &left_zones[next_left++ % 16];
                            read_stick(stick, mode, count, data, base, width, stride);
                            layer.left = stick;
                        }
                        pos += bytes;
                    }
                }
            }

            if (data + pos + 1 <= end) {
                unsigned base = pos;
                layer.right_enabled = data[pos++];
                if (layer.right_enabled) {
                    unsigned bytes =
                        mapping_config.version >= 8 ? sizeof(StickZones) : sizeof(StickZones) - 8;
                    if (fits_layer(data + pos + bytes, end)) {
                        uint8_t mode = data[pos];
                        uint8_t count = data[pos + 1];
                        if (count <= 8) {
                            StickZones *stick = &right_zones[next_right++ % 16];
                            read_stick(stick, mode, count, data, base, width, stride);
                            layer.right = stick;
                        }
                    }
                }
            }
        }

        index_zones();
        index_modifiers();
    }
    return 1;
}

static bool read_slot_header(const MappingConfig *config, const uint8_t *data, uint32_t size,
                             uint8_t *layers)
{
    if (!config->slot_count) {
        puts("Error: slot_count is 0");
        return false;
    }
    if (size < XMUL_LAYERS) {
        puts("Error: Insufficient data for slot header");
        return false;
    }
    *layers = data[XMUL_GLOBAL];
    return true;
}

static bool read_policy(MappingConfig *config, const uint8_t *data, uint32_t size)
{
    if (size < 20)
        return false;
    config->hold_ms = read_u16(data + 12);
    config->double_ms = read_u16(data + 14);
    memcpy(config->policy, data + 16, sizeof config->policy);
    return true;
}

static bool read_header(MappingConfig *config, const uint8_t *data, uint32_t size, uint8_t *layers)
{
    if (size < 12) {
        puts("Error: Insufficient data for global header");
    } else {
        memcpy(config->magic, data, sizeof config->magic);
        memcpy(&config->version, data + 4, sizeof config->version);
        config->slot_count = data[8];
        memcpy(config->options, data + 9, sizeof config->options);

        if (!read_policy(config, data, size)) {
            puts("Error: Insufficient data for runtime policies");
            return false;
        }
        return read_slot_header(config, data, size, layers);
    }
    return false;
}

static int apply_config(MappingConfig *config)
{
    mapping_config = *config;
    int ok = rebuild_layer(0);
    if (!ok) {
        puts("Error: Failed to rebuild default layer index");
        return 0;
    }
    if (!layer.shift_key)
        layer.shift_key = KEY_COUNT;
    index_modifiers();
    reset_actions(config, &runtime, NULL, NULL, 0);
    reset_curves();
    return ok;
}

static bool too_many_layers(uint8_t count)
{
    if (count > XMUL_MAX_LAYERS)
        return true;
    return false;
}

static unsigned first_layer_offset(MappingConfig *config, const uint8_t *data, uint32_t size,
                                   uint8_t *layers)
{
    return read_header(config, data, size, layers) ? XMUL_LAYERS : 0;
}

int load_mapping(MappingConfig *config, const uint8_t *data, uint32_t size)
{
    if (!config || !data) {
        puts("Error: Invalid parameters");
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
    unsigned offset = first_layer_offset(config, data, size, &layers);
    if (!offset)
        return 0;

    switch (layers) {
        case 0:
            puts("Warning: Binary has 0 layers, setting to 1 (empty default layer).");
            config->layer_count = 1;
            for (uint8_t i = 0; i < XMUL_MAX_LAYERS; ++i)
                config->layers[i] = NULL;
            config->address = (uintptr_t)data;
            config->size = offset;
            puts("Empty default layer will be initialized (no layer data in binary).");
            break;
        default:
            config->layer_count = layers;
            if (too_many_layers(layers)) {
                printf("Error: Layer count %u exceeds maximum %d\n", (unsigned)layers,
                       XMUL_MAX_LAYERS);
                return 0;
            }
            config->address = (uintptr_t)data;

            for (uint8_t i = 0; i < layers; ++i) {
                config->layers[i] = data + offset;
                if (offset + XMUL_LAYER > size) {
                    printf("Error: Insufficient data for layer %d header\n", i);
                    return 0;
                }

                uint8_t width = config->version >= 8 ? sizeof(Action) : sizeof(Action) - 1;
                uint8_t step_size = width + 3;
                uint16_t activators = data[offset + 2] | (data[offset + 3] << 8);
                uint16_t macros = data[offset + 4] | (data[offset + 5] << 8);
                offset += XMUL_LAYER;

                for (uint16_t j = 0; j < activators; ++j) {
                    if (offset + XMUL_ACTIVATOR > size) {
                        printf("Error: Insufficient data for activator %d header\n", j);
                        return 0;
                    }
                    uint8_t count = data[offset + 1];
                    unsigned bytes = count * (width + 1);
                    if (offset + XMUL_ACTIVATOR + bytes > size) {
                        printf("Error: Insufficient data for activator %d (count=%d)\n", j, count);
                        return 0;
                    }
                    offset += XMUL_ACTIVATOR + bytes;
                }

                for (uint16_t j = 0; j < macros; ++j) {
                    if (offset + XMUL_MACRO > size) {
                        printf("Error: Insufficient data for macro %d header\n", j);
                        return 0;
                    }
                    uint8_t count = data[offset + 4];
                    if (offset + XMUL_MACRO + count * step_size > size) {
                        printf("Error: Insufficient data for macro %d (action_count=%d)\n", j,
                               count);
                        return 0;
                    }
                    offset += XMUL_MACRO + count * step_size;
                }

                if (config->version >= 7) {
                    if (offset + 1 > size) {
                        puts("Error: Insufficient data for trigger_zones_left enable flag");
                        return 0;
                    }
                    if (data[offset++]) {
                        if (offset + 1 > size) {
                            puts("Error: Insufficient data for trigger_zones_left count");
                            return 0;
                        }
                        uint8_t count = data[offset++];
                        if (count > 0 && count <= 4) {
                            if (offset + count * (width + 2) > size) {
                                printf("Error: Insufficient data for trigger_zones_left "
                                       "zones (count=%d)\n",
                                       count);
                                return 0;
                            }
                            offset += count * (width + 2);
                        }
                    }

                    if (offset + 1 > size) {
                        puts("Error: Insufficient data for trigger_zones_right enable flag");
                        return 0;
                    }
                    if (data[offset++]) {
                        if (offset + 1 > size) {
                            puts("Error: Insufficient data for trigger_zones_right count");
                            return 0;
                        }
                        uint8_t count = data[offset++];
                        if (count > 0 && count <= 4) {
                            if (offset + count * (width + 2) > size) {
                                printf("Error: Insufficient data for trigger_zones_right "
                                       "zones (count=%d)\n",
                                       count);
                                return 0;
                            }
                            offset += count * (width + 2);
                        }
                    }

                    if (offset + 1 > size) {
                        puts("Error: Insufficient data for stick_zones_left enable flag");
                        return 0;
                    }
                    if (data[offset++]) {
                        size_t stick_size = 2 + 8 * step_size;
                        if (offset + stick_size > size) {
                            printf("Error: Insufficient data for stick_zones_left "
                                   "(StickZoneList, need %zu bytes)\n",
                                   stick_size);
                            return 0;
                        }
                        offset += stick_size;
                    }

                    if (offset + 1 > size) {
                        puts("Error: Insufficient data for stick_zones_right enable flag");
                        return 0;
                    }
                    if (data[offset++]) {
                        size_t stick_size = 2 + 8 * step_size;
                        if (offset + stick_size > size) {
                            printf("Error: Insufficient data for stick_zones_right "
                                   "(StickZoneList, need %zu bytes)\n",
                                   stick_size);
                            return 0;
                        }
                        offset += stick_size;
                    }
                }
            }
            config->size = offset;
            break;
    }

    if (!load_gyro_mappings(data, offset, size, config->version, config->layer_count))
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
        printf("Error: Layer ID %u exceeds maximum %u\n", id, mapping_config.layer_count - 1);
        return 0;
    }
    int ok = rebuild_layer(id);
    if (!ok) {
        printf("Error: Failed to rebuild layer index for layer %u\n", id);
        return 0;
    }
    return ok;
}
