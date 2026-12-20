#include "mapping/config.h"
#include "base/bytes.h"
#include "mapping/curve_profile.h"
#include "mapping/curves.h"
#include "mapping/layer_index.h"
#include "mapping/layers.h"
#include "mapping/tilt_load.h"
#include "mapping/validate.h"
#include <stdbool.h>

void clear_layer(MappingLayer *layer)
{
    memset(layer, 0, sizeof *layer);
    layer->shift_key = KEY_COUNT;
    memset(layer->activators, 0, sizeof layer->activators);
    memset(layer->macros, 0, sizeof layer->macros);
    memset((void *)layer->macro_index, 0, sizeof layer->macro_index);
    for (int i = 0; i < KEY_COUNT; ++i) {
        layer->keys[i].flags = 0;
        layer->keys[i].consumed = 0;
    }
}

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

static void read_macro(MappingLayer *layer, Macro *macro, const uint8_t *record, unsigned width)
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
        index_layer(layer, &macro->steps[i].action);
    }
}

/* The table is the mode, the count and eight zone slots. A stick without a
 * table, or with a count past the slots, keeps no zones. */
static void read_stick(StickZones *stick, const StickSection *section, unsigned width)
{
    const uint8_t *table = section->table;
    stick->enabled = section->enabled;
    if (!table || table[1] > XMUL_STICK_ZONES)
        return;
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

static void mark_event(MappingLayer *layer, uint8_t when, uint8_t source, uint32_t bit)
{
    switch (when) {
        case ON_HOLD:
            layer->hold |= bit;
            layer->features |= FEATURE_KEYS;
            layer->keys[source].hold = 1;
            break;
        case ON_PRESS:
        case ON_RELEASE:
            layer->edge |= bit;
            layer->features |= FEATURE_KEYS;
            layer->keys[source].edge = 1;
            break;
        case ON_TAP:
        case ON_LONG_PRESS:
        case ON_DOUBLE_PRESS:
            layer->gesture |= bit;
            layer->features |= FEATURE_KEYS | FEATURE_GESTURES;
            layer->keys[source].gesture = 1;
            if (when == ON_LONG_PRESS)
                layer->keys[source].long_press = 1;
            else if (when == ON_DOUBLE_PRESS)
                layer->keys[source].double_press = 1;
            break;
        case ON_TOGGLE:
            layer->toggle |= bit;
            layer->features |= FEATURE_KEYS;
            layer->keys[source].toggle = 1;
            break;
        default:
            break;
    }
}

static void index_zones(MappingLayer *layer)
{
    for (Side side = LEFT; side < SIDES; ++side) {
        const TriggerZones *trigger = &layer->triggers[side];
        if (trigger->enabled && trigger->count) {
            layer->features |= FEATURE_TRIGGERS;
            for (uint8_t i = 0; i < trigger->count; ++i)
                index_layer(layer, &trigger->zones[i].action);
        }
    }
    for (Side side = LEFT; side < SIDES; ++side) {
        const StickZones *stick = &layer->sticks[side];
        if (stick->enabled && stick->count) {
            layer->features |= FEATURE_STICKS;
            for (uint8_t i = 0; i < stick->count && i < XMUL_STICK_ZONES; ++i)
                index_layer(layer, &stick->zones[i].action);
        }
    }
}

static void reset_index(MappingLayer *layer)
{
    layer->mapped = 0;
    layer->consumed = 0;
    memset(layer->keys, 0, sizeof layer->keys);
    memset(layer->triggers, 0, sizeof layer->triggers);
    memset(layer->sticks, 0, sizeof layer->sticks);

    layer->hold = 0;
    layer->edge = 0;
    layer->gesture = 0;
    layer->toggle = 0;
    layer->special = 0;
    layer->actions = 0;
    layer->features = 0;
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

static void index_key(MappingLayer *layer, const Activator *key)
{
    unsigned source = key->source;
    if (source >= KEY_COUNT)
        return;
    uint32_t bit = 1u << source;
    layer->mapped |= bit;
    for (uint8_t i = 0; i < key->count; ++i) {
        const BindingAction *binding = &key->bindings[i];
        index_layer(layer, &binding->action);
        if (has_special_action(&binding->action))
            layer->special |= bit;
        mark_event(layer, binding->when, source, bit);
    }
}

/* A trigger's zone records are each a low and a high bound and an action of
 * the given width. A trigger without records, or with more than the layer
 * holds, keeps no zones. */
static void read_trigger(TriggerZones *trigger, const TriggerSection *section, unsigned width)
{
    trigger->enabled = section->enabled;
    if (!section->zones || !section->count || section->count > XMUL_MAX_TRIGGER_ZONES)
        return;
    trigger->count = section->count;
    const uint8_t *record = section->zones;
    for (uint8_t i = 0; i < trigger->count; ++i) {
        TriggerZone *zone = &trigger->zones[i];
        zone->low = record[0];
        zone->high = record[1];
        memcpy(&zone->action, record + 2, width);
        record += width + 2;
    }
}

/* Only one layer is expanded at a time. Changing layers replays the slot
 * from the addresses collected by load_mapping(), which has already
 * refused a layer that does not fit. */
static bool expand_layer(MappingLayer *layer, Cursor *cursor, unsigned version)
{
    LayerHeader header;
    if (!take_layer(cursor, &header))
        return false;
    if (header.activators > XMUL_MAX_ACTIVATORS || header.macros > XMUL_MAX_MACROS)
        return false;
    layer->id = header.id;
    layer->mode = header.mode;
    layer->activator_count = header.activators;
    layer->macro_count = header.macros;

    unsigned width = action_size(version);
    reset_index(layer);

    memset(layer->activators, 0, sizeof layer->activators);
    for (uint16_t i = 0; i < header.activators; ++i) {
        const uint8_t *record = take_activator(cursor, version);
        if (!record || record[1] > XMUL_MAX_BINDINGS)
            return false;
        read_bindings(&layer->activators[i], record, width);
        index_key(layer, &layer->activators[i]);
    }

    memset(layer->macros, 0, sizeof layer->macros);
    memset((void *)layer->macro_index, 0, sizeof layer->macro_index);
    for (uint16_t i = 0; i < header.macros; ++i) {
        const uint8_t *record = take_macro(cursor, version);
        if (!record || record[4] > XMUL_MAX_STEPS)
            return false;
        layer->features |= FEATURE_MACROS;
        layer->actions |= 1u << 6;
        read_macro(layer, &layer->macros[i], record, width);
        layer->macro_index[i] = &layer->macros[i];
    }

    if (xmul_has_zones(version)) {
        ZoneSections zones;
        if (!take_zones(cursor, version, &zones))
            return false;
        for (Side side = LEFT; side < SIDES; ++side)
            read_trigger(&layer->triggers[side], &zones.trigger[side], width);
        for (Side side = LEFT; side < SIDES; ++side)
            read_stick(&layer->sticks[side], &zones.stick[side], width);
    }

    index_zones(layer);
    index_modifiers(layer);
    return true;
}

bool select_layer(const MappingConfig *config, MappingLayer *layer, uint8_t id)
{
    if (id >= config->layer_count)
        return false;

    const uint8_t *data = config->layers[id];
    if (!data) {
        clear_layer(layer);
        return true;
    }
    Cursor cursor = {data, (const uint8_t *)(config->address + config->size)};
    return expand_layer(layer, &cursor, config->version);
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

static bool apply_config(MappingRuntime *rt, const MappingConfig *config, MappingLayer *layer)
{
    if (!select_layer(config, layer, 0))
        return false;
    if (!layer->shift_key)
        layer->shift_key = KEY_COUNT;
    index_modifiers(layer);
    reset_actions(rt, config, NULL, false);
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

/* The caller's configuration is the live one, so it changes only after the
 * whole blob has been checked. */
bool load_mapping(MappingRuntime *rt, MappingConfig *live, MappingLayer *layer, const uint8_t *data,
                  uint32_t size)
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
    return apply_config(rt, live, layer);
}
