#include "mapping/config.h"
#include "base/bytes.h"
#include "mapping/curve_profile.h"
#include "mapping/curves.h"
#include "mapping/layer_index.h"
#include "mapping/layers.h"
#include "mapping/runtime.h"
#include "mapping/tilt_load.h"
#include "mapping/validate.h"
#include <stdbool.h>

MappingConfig mapping_config;
MappingLayer layer;

enum { TRIGGER_POOL = 32, STICK_POOL = 16 };

/* Where the zones of the expanded layer live. Every expansion takes the next
 * entry of each pool, in a ring, and the layer points at what it took. Only
 * expand_layer() and index_triggers() write here. */
static struct {
    TriggerZone trigger[TRIGGER_POOL][XMUL_MAX_TRIGGER_ZONES];
    StickZones left[STICK_POOL], right[STICK_POOL];
    uint8_t next_trigger, next_left, next_right;
} zone_pools;

const TriggerZone *index_triggers(const uint8_t *data, uint8_t count, uint8_t width)
{
    if (!count || count > 4)
        return NULL;
    TriggerZone *zones = zone_pools.trigger[zone_pools.next_trigger++ % TRIGGER_POOL];
    memset(zones, 0, sizeof zone_pools.trigger[0]);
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

void clear_layer(void)
{
    memset(&layer, 0, sizeof layer);
    layer.shift_key = KEY_COUNT;
    memset(layer.activators, 0, sizeof layer.activators);
    memset(layer.macros, 0, sizeof layer.macros);
    memset((void *)layer.macro_index, 0, sizeof layer.macro_index);
    for (int i = 0; i < KEY_COUNT; ++i) {
        layer.keys[i].flags = 0;
        layer.keys[i].consumed = 0;
    }
}

/* The loader keeps the original blob for as long as the slot is active. */
#define CONFIG_END ((const uint8_t *)(mapping_config.size + mapping_config.address))

static void read_bindings(Activator *key, const uint8_t *record, unsigned width)
{
    memset(key, 0, sizeof *key);
    key->source = record[0];
    key->count = record[1];
    for (uint8_t i = 0; i < key->count; ++i) {
        const uint8_t *binding = record + XMUL_ACTIVATOR + i * (width + 1);
        key->bindings[i].when = binding[0];
        memcpy(&key->bindings[i].action, binding + 1, width);
    }
}

static void read_macro(Macro *macro, const uint8_t *record, unsigned width)
{
    memset(macro, 0, sizeof *macro);
    macro->id = record[0];
    macro->mode = record[1];
    macro->interval = read_u16(record + 2);
    macro->count = record[4];
    macro->flags = record[5];
    for (uint8_t i = 0; i < macro->count; ++i) {
        const uint8_t *step = record + XMUL_MACRO + i * (width + 3);
        macro->steps[i].event = step[0];
        memcpy(&macro->steps[i].action, step + 1, width);
        macro->steps[i].time = read_u16(step + 1 + width);
        index_layer(&macro->steps[i].action);
    }
}

/* The table is the mode, the count and eight zone slots. */
static void read_stick(StickZones *stick, const uint8_t *table, unsigned width)
{
    stick->mode = table[0];
    stick->count = table[1];
    for (uint8_t i = 0; i < stick->count; ++i) {
        const uint8_t *record = table + 2 + i * (width + 3);
        StickZone *zone = &stick->zones[i];
        zone->low = record[0];
        zone->high = record[1];
        zone->sector = record[2];
        memset(&zone->action, 0, sizeof zone->action);
        memcpy(&zone->action, record + 3, width);
    }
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

static bool has_special_action(const Action *action)
{
    switch (action->type) {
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
            return true;
        default:
            return false;
    }
}

static void index_key(const Activator *key)
{
    unsigned source = key->source;
    if (source >= KEY_COUNT)
        return;
    uint32_t bit = 1u << source;
    layer.mapped |= bit;
    for (uint8_t i = 0; i < key->count; ++i) {
        const BindingAction *binding = &key->bindings[i];
        index_layer(&binding->action);
        if (has_special_action(&binding->action))
            layer.special |= bit;
        mark_event(binding->when, source, bit);
    }
}

static void read_trigger(const TriggerSection *section, unsigned width, uint8_t *enabled,
                         const TriggerZone **zones, uint8_t *count)
{
    *enabled = section->enabled;
    if (section->zones) {
        *zones = index_triggers(section->zones, section->count, width);
        *count = section->count;
    }
}

static const StickZones *expand_stick(const StickSection *section, unsigned width, StickZones *pool,
                                      uint8_t *next)
{
    if (!section->table || section->table[1] > XMUL_STICK_ZONES)
        return NULL;
    StickZones *stick = &pool[(*next)++ % STICK_POOL];
    read_stick(stick, section->table, width);
    return stick;
}

/* Only one layer is expanded at a time. Changing layers replays the slot
 * from the addresses collected by load_mapping(), which has already
 * refused a layer that does not fit. */
static bool expand_layer(Cursor *cursor, unsigned version)
{
    LayerHeader header;
    if (!take_layer(cursor, &header))
        return false;
    if (header.activators > XMUL_MAX_ACTIVATORS || header.macros > XMUL_MAX_MACROS)
        return false;
    layer.id = header.id;
    layer.mode = header.mode;
    layer.activator_count = header.activators;
    layer.macro_count = header.macros;

    unsigned width = action_size(version);
    reset_index();

    memset(layer.activators, 0, sizeof layer.activators);
    for (uint16_t i = 0; i < header.activators; ++i) {
        const uint8_t *record = take_activator(cursor, version);
        if (!record || record[1] > XMUL_MAX_BINDINGS)
            return false;
        read_bindings(&layer.activators[i], record, width);
        index_key(&layer.activators[i]);
    }

    memset(layer.macros, 0, sizeof layer.macros);
    memset((void *)layer.macro_index, 0, sizeof layer.macro_index);
    for (uint16_t i = 0; i < header.macros; ++i) {
        const uint8_t *record = take_macro(cursor, version);
        if (!record || record[4] > XMUL_MAX_STEPS)
            return false;
        layer.features |= FEATURE_MACROS;
        layer.actions |= 1u << 6;
        read_macro(&layer.macros[i], record, width);
        layer.macro_index[i] = &layer.macros[i];
    }

    if (xmul_has_zones(version)) {
        ZoneSections zones;
        if (!take_zones(cursor, version, &zones))
            return false;
        read_trigger(&zones.trigger[0], width, &layer.lt_enabled, &layer.lt, &layer.lt_count);
        read_trigger(&zones.trigger[1], width, &layer.rt_enabled, &layer.rt, &layer.rt_count);
        layer.left_enabled = zones.stick[0].enabled;
        layer.left = expand_stick(&zones.stick[0], width, zone_pools.left, &zone_pools.next_left);
        layer.right_enabled = zones.stick[1].enabled;
        layer.right =
            expand_stick(&zones.stick[1], width, zone_pools.right, &zone_pools.next_right);
    }

    index_zones();
    index_modifiers();
    return true;
}

static bool rebuild_layer(uint8_t id)
{
    if (id >= mapping_config.layer_count)
        return false;

    const uint8_t *data = mapping_config.layers[id];
    if (!data) {
        clear_layer();
        return true;
    }
    Cursor cursor = {data, CONFIG_END};
    return expand_layer(&cursor, mapping_config.version);
}

/* Copy what the engine keeps of the header. The engine takes the version as
 * all four bytes, where the checks before it looked at the low one. A blob
 * with no slot is refused. */
static bool read_header(MappingConfig *config, const uint8_t *data, uint32_t size, uint8_t *layers)
{
    const XmulHeader *header = xmul_open(data, size);
    if (!header || !header->slot_count)
        return false;

    memcpy(config->magic, header->magic, sizeof config->magic);
    config->version = get_le32(data + offsetof(XmulHeader, version));
    config->slot_count = header->slot_count;
    memcpy(config->options, header->options, sizeof config->options);
    config->hold_ms = header->hold_ms;
    config->double_ms = header->double_ms;
    memcpy(config->policy, header->policy, sizeof config->policy);
    *layers = header->layers;
    return true;
}

static bool apply_config(MappingConfig *config)
{
    mapping_config = *config;
    if (!rebuild_layer(0))
        return false;
    if (!layer.shift_key)
        layer.shift_key = KEY_COUNT;
    index_modifiers();
    reset_actions(config, &runtime, NULL, NULL, 0);
    reset_curves();
    return true;
}

static bool too_many_layers(uint8_t count)
{
    if (count > XMUL_MAX_LAYERS)
        return true;
    return false;
}

/* Walk one layer and refuse counts beyond what the expanded layer holds. */
static bool layer_fits(Cursor *cursor, unsigned version)
{
    LayerHeader header;
    if (!take_layer(cursor, &header))
        return false;
    if (header.activators > XMUL_MAX_ACTIVATORS || header.macros > XMUL_MAX_MACROS)
        return false;

    for (uint16_t i = 0; i < header.activators; ++i) {
        const uint8_t *key = take_activator(cursor, version);
        if (!key || key[0] >= KEY_COUNT || key[1] > XMUL_MAX_BINDINGS)
            return false;
    }
    for (uint16_t i = 0; i < header.macros; ++i) {
        const uint8_t *macro = take_macro(cursor, version);
        if (!macro || macro[4] > XMUL_MAX_STEPS)
            return false;
    }

    return !xmul_has_zones(version) || take_zones(cursor, version, NULL);
}

/* The caller's configuration is usually the live one, so it changes only
 * after the whole blob has been checked. */
bool load_mapping(MappingConfig *live, const uint8_t *data, uint32_t size)
{
    if (!live || !data)
        return false;
    if (!check_config(data, size))
        return false;

    MappingConfig parsed;
    MappingConfig *config = &parsed;
    memset(config, 0, sizeof *config);
    memcpy(config->magic, XMUL_MAGIC, sizeof config->magic);
    config->version = 3;
    config->slot_count = 1;
    config->hold_ms = 300;
    config->double_ms = 400;
    config->layer_count = 1;

    uint8_t layers;
    if (!read_header(config, data, size, &layers))
        return false;
    unsigned offset = XMUL_LAYERS;

    switch (layers) {
        case 0:
            config->layer_count = 1;
            for (uint8_t i = 0; i < XMUL_MAX_LAYERS; ++i)
                config->layers[i] = NULL;
            config->address = (uintptr_t)data;
            config->size = offset;
            break;
        default:
            config->layer_count = layers;
            if (too_many_layers(layers))
                return false;
            config->address = (uintptr_t)data;

            Cursor cursor = cursor_at(data + offset, size - offset);
            for (uint8_t i = 0; i < layers; ++i) {
                config->layers[i] = cursor.at;
                if (!layer_fits(&cursor, config->version))
                    return false;
            }
            offset = cursor.at - data;
            config->size = offset;
            break;
    }

    if (!load_gyro_mappings(data, offset, size, config->version, config->layer_count))
        return false;
    if (xmul_has_curves(config->version) && offset < size) {
        if (!load_curves(data, offset, size) && xmul_is_strict(config->version))
            return false;
    }
    *live = parsed;
    return apply_config(live);
}

bool select_layer(uint8_t id)
{
    return rebuild_layer(id);
}
