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
}

static bool read_bindings(Activator *key, const XmulActivator *record, Cursor *bindings,
                          unsigned width)
{
    memset(key, 0, sizeof *key);
    key->source = record->source;
    key->count = record->count;
    for (uint8_t i = 0; i < key->count; ++i) {
        BindingAction *binding = &key->bindings[i];
        if (!take_u8(bindings, &binding->when) || !take_action(bindings, width, &binding->action))
            return false;
    }
    return true;
}

static bool read_macro(MappingLayer *layer, Macro *macro, const XmulMacro *record, Cursor *steps,
                       unsigned width)
{
    memset(macro, 0, sizeof *macro);
    macro->id = record->id;
    macro->mode = record->mode;
    macro->interval = record->interval;
    macro->count = record->steps;
    macro->flags = record->flags;
    for (uint8_t i = 0; i < macro->count; ++i) {
        /* The macro is packed: the time cannot be read in place. */
        uint16_t time;
        if (!take_u8(steps, &macro->steps[i].event) ||
            !take_action(steps, width, &macro->steps[i].action) || !take_u16(steps, &time))
            return false;
        macro->steps[i].time = time;
        index_layer(layer, &macro->steps[i].action);
    }
    return true;
}

/* A stick with a count past its eight zone slots keeps no zones. */
static bool read_stick(StickZones *stick, const StickSection *section, unsigned width)
{
    stick->enabled = section->enabled;
    if (!section->enabled || section->count > XMUL_STICK_ZONES)
        return true;
    stick->mode = section->mode;
    stick->count = section->count;
    Cursor records = section->zones;
    for (uint8_t i = 0; i < stick->count; ++i) {
        StickZone *zone = &stick->zones[i];
        if (!take_u8(&records, &zone->low) || !take_u8(&records, &zone->high) ||
            !take_u8(&records, &zone->sector) || !take_action(&records, width, &zone->action))
            return false;
    }
    return true;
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

/* A trigger without zone records, or with more than the layer holds, keeps
 * no zones. */
static bool read_trigger(TriggerZones *trigger, const TriggerSection *section, unsigned width)
{
    trigger->enabled = section->enabled;
    if (!section->enabled || !section->count || section->count > XMUL_MAX_TRIGGER_ZONES)
        return true;
    trigger->count = section->count;
    Cursor records = section->zones;
    for (uint8_t i = 0; i < trigger->count; ++i) {
        TriggerZone *zone = &trigger->zones[i];
        if (!take_u8(&records, &zone->low) || !take_u8(&records, &zone->high) ||
            !take_action(&records, width, &zone->action))
            return false;
    }
    return true;
}

static bool expand_activators(MappingLayer *layer, Cursor *cursor, unsigned version)
{
    memset(layer->activators, 0, sizeof layer->activators);
    for (uint16_t i = 0; i < layer->activator_count; ++i) {
        Cursor bindings;
        const XmulActivator *record = open_activator(cursor, version, &bindings);
        if (!record || record->count > XMUL_MAX_BINDINGS ||
            !read_bindings(&layer->activators[i], record, &bindings, action_size(version)))
            return false;
        index_key(layer, &layer->activators[i]);
    }
    return true;
}

static bool expand_macros(MappingLayer *layer, Cursor *cursor, unsigned version)
{
    memset(layer->macros, 0, sizeof layer->macros);
    memset((void *)layer->macro_index, 0, sizeof layer->macro_index);
    for (uint16_t i = 0; i < layer->macro_count; ++i) {
        Cursor steps;
        const XmulMacro *record = open_macro(cursor, version, &steps);
        if (!record || record->steps > XMUL_MAX_STEPS)
            return false;
        layer->features |= FEATURE_MACROS;
        layer->actions |= BINDS_MACRO;
        if (!read_macro(layer, &layer->macros[i], record, &steps, action_size(version)))
            return false;
        layer->macro_index[i] = &layer->macros[i];
    }
    return true;
}

static bool expand_zones(MappingLayer *layer, Cursor *cursor, unsigned version)
{
    unsigned width = action_size(version);
    ZoneSections zones;
    if (!take_zones(cursor, version, &zones))
        return false;
    for (Side side = LEFT; side < SIDES; ++side)
        if (!read_trigger(&layer->triggers[side], &zones.trigger[side], width))
            return false;
    for (Side side = LEFT; side < SIDES; ++side)
        if (!read_stick(&layer->sticks[side], &zones.stick[side], width))
            return false;
    index_zones(layer);
    return true;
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

    reset_index(layer);
    if (!expand_activators(layer, cursor, version) || !expand_macros(layer, cursor, version))
        return false;
    if (xmul_has_zones(version) && !expand_zones(layer, cursor, version))
        return false;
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

/* Walk one layer and refuse counts beyond what the expanded layer holds. */
static bool layer_fits(Cursor *cursor, unsigned version)
{
    LayerHeader header;
    if (!take_layer(cursor, &header))
        return false;
    if (header.activators > XMUL_MAX_ACTIVATORS || header.macros > XMUL_MAX_MACROS)
        return false;

    for (uint16_t i = 0; i < header.activators; ++i) {
        Cursor bindings;
        const XmulActivator *key = open_activator(cursor, version, &bindings);
        if (!key || key->source >= KEY_COUNT || key->count > XMUL_MAX_BINDINGS)
            return false;
    }
    for (uint16_t i = 0; i < header.macros; ++i) {
        Cursor steps;
        const XmulMacro *macro = open_macro(cursor, version, &steps);
        if (!macro || macro->steps > XMUL_MAX_STEPS)
            return false;
    }

    return !xmul_has_zones(version) || take_zones(cursor, version, NULL);
}

/* Note where each layer starts and where the last one ends. A blob without
 * layers still has a base layer, which binds nothing. */
static bool locate_layers(MappingConfig *config, const uint8_t *data, uint32_t size, uint8_t layers)
{
    if (layers > XMUL_MAX_LAYERS)
        return false;
    Cursor cursor = cursor_at(data + XMUL_LAYERS, size - XMUL_LAYERS);
    for (uint8_t i = 0; i < layers; ++i) {
        config->layers[i] = cursor.at;
        if (!layer_fits(&cursor, config->version))
            return false;
    }
    config->layer_count = layers ? layers : 1;
    config->address = (uintptr_t)data;
    config->size = cursor.at - data;
    return true;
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

    MappingConfig config;
    memset(&config, 0, sizeof config);
    uint8_t layers;
    if (!read_header(&config, data, size, &layers) || !locate_layers(&config, data, size, layers))
        return false;

    /* The motion mappings and the curves follow the last layer. */
    uint32_t offset = config.size;
    if (!load_gyro_mappings(data, offset, size, config.version, config.layer_count))
        return false;
    if (xmul_has_curves(config.version) && offset < size) {
        if (!load_curves(data, offset, size) && xmul_is_strict(config.version))
            return false;
    }
    *live = config;
    return apply_config(rt, live, layer);
}
