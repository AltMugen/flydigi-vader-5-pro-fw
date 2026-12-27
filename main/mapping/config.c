#include "mapping/config.h"
#include "base/bytes.h"
#include "mapping/curve_profile.h"
#include "mapping/curves.h"
#include "mapping/layer_index.h"
#include "mapping/layers.h"
#include "mapping/tilt_load.h"
#include "mapping/validate.h"
#include <stdbool.h>

/* Only the two large expanded-layer arrays use this byte-exact clear.
 * Their member offsets need not be word-aligned. Reach alignment with
 * byte stores, then clear object representations with constant-size
 * memcpy (no typed alias of an Activator or Macro), and finish the tail. */
__attribute__((noinline)) static void clear_expanded_storage(void *data, size_t size)
{
    uint8_t *p = data;
    while (size && ((uintptr_t)p & (sizeof(uint32_t) - 1))) {
        *p++ = 0;
        --size;
    }
    const uint32_t zero = 0;
    while (size >= 4 * sizeof zero) {
        memcpy(p, &zero, sizeof zero);
        memcpy(p + sizeof zero, &zero, sizeof zero);
        memcpy(p + 2 * sizeof zero, &zero, sizeof zero);
        memcpy(p + 3 * sizeof zero, &zero, sizeof zero);
        p += 4 * sizeof zero;
        size -= 4 * sizeof zero;
    }
    while (size >= sizeof zero) {
        memcpy(p, &zero, sizeof zero);
        p += sizeof zero;
        size -= sizeof zero;
    }
    while (size) {
        *p++ = 0;
        --size;
    }
}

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
        MacroStep *step = &macro->steps[i];
        if (!take_u8(steps, &step->event) || !take_action(steps, width, &step->action) ||
            !take_u16(steps, &step->time))
            return false;
        index_layer(layer, &step->action);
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

static void mark_event(MappingLayer *layer, uint8_t when, uint8_t source)
{
    switch (when) {
        case ON_HOLD:
            layer->features |= FEATURE_KEYS;
            layer->keys[source].hold = 1;
            break;
        case ON_PRESS:
        case ON_RELEASE:
            layer->features |= FEATURE_KEYS;
            layer->keys[source].edge = 1;
            break;
        case ON_TAP:
        case ON_LONG_PRESS:
        case ON_DOUBLE_PRESS:
            layer->features |= FEATURE_KEYS | FEATURE_GESTURES;
            layer->keys[source].gesture = 1;
            if (when == ON_LONG_PRESS)
                layer->keys[source].long_press = 1;
            else if (when == ON_DOUBLE_PRESS)
                layer->keys[source].double_press = 1;
            break;
        case ON_TOGGLE:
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
    layer->actions = 0;
    layer->features = 0;
}

static void index_key(MappingLayer *layer, const Activator *key)
{
    unsigned source = key->source;
    uint32_t bit = 1u << source;
    layer->mapped |= bit;
    for (uint8_t i = 0; i < key->count; ++i) {
        const BindingAction *binding = &key->bindings[i];
        index_layer(layer, &binding->action);
        mark_event(layer, binding->when, source);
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

/* An activator for a source past the last key is stepped over: there is no
 * key for it to watch. The layer keeps the others, in their order. */
static bool expand_activators(MappingLayer *layer, Cursor *cursor, unsigned version)
{
    clear_expanded_storage(layer->activators, sizeof layer->activators);
    uint16_t records = layer->activator_count;
    layer->activator_count = 0;
    for (uint16_t i = 0; i < records; ++i) {
        Cursor bindings;
        const XmulActivator *record = open_activator(cursor, version, &bindings);
        if (!record || record->count > XMUL_MAX_BINDINGS)
            return false;
        if (record->source >= KEY_COUNT)
            continue;
        Activator *key = &layer->activators[layer->activator_count++];
        if (!read_bindings(key, record, &bindings, action_size(version)))
            return false;
        index_key(layer, key);
    }
    return true;
}

static bool expand_macros(MappingLayer *layer, Cursor *cursor, unsigned version)
{
    clear_expanded_storage(layer->macros, sizeof layer->macros);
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
 * from the addresses that check_blob() collected, which has already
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

/* A blob without layers still has a base layer, which binds nothing. */
static inline uint8_t layers_in_use(const CheckedMapping *mapping)
{
    return mapping->layer_count ? mapping->layer_count : 1;
}

/* Copy what the engine keeps of the header. */
static void read_header(MappingConfig *config, const CheckedMapping *mapping)
{
    const XmulHeader *header = (const XmulHeader *)mapping->data;
    config->version = mapping->version;
    config->double_ms = header->double_ms;
    config->layer_count = layers_in_use(mapping);
    config->address = (uintptr_t)mapping->data;
    config->size = mapping->end;
    for (uint8_t i = 0; i < XMUL_MAX_LAYERS; ++i)
        config->layers[i] = mapping->layers[i];
}

static bool apply_config(MappingRuntime *rt, const MappingConfig *config, MappingLayer *layer)
{
    if (!select_layer(config, layer, 0))
        return false;
    if (!layer->shift_key)
        layer->shift_key = KEY_COUNT;
    index_modifiers(layer);
    reset_actions(rt, NULL, false);
    reset_curves();
    return true;
}

/* The caller's configuration is the live one, so it changes only after the
 * motion mappings and the curves have loaded too. */
static bool load_checked(MappingRuntime *rt, MappingConfig *live, MappingLayer *layer,
                         const CheckedMapping *mapping)
{
    /* The motion mappings and the curves follow the last layer. */
    const uint8_t *data = mapping->data;
    uint32_t offset = mapping->end, size = mapping->size;
    uint8_t layers = layers_in_use(mapping);
    if (!load_gyro_mappings(data, offset, size, mapping->version, layers))
        return false;
    if (xmul_has_curves(mapping->version) && offset < size) {
        if (!load_curves(data, offset, size) && xmul_is_strict(mapping->version))
            return false;
    }
    read_header(live, mapping);
    return apply_config(rt, live, layer);
}

/* load_curves() refuses only a blob that has nothing after its layers, and
 * load_checked() does not ask it then. */
bool can_load_mapping(const uint8_t *data, uint32_t size)
{
    CheckedMapping mapping;
    return check_blob(data, size, &mapping) &&
           check_gyro_mappings(data, mapping.end, size, mapping.version, layers_in_use(&mapping));
}

bool load_mapping(MappingRuntime *rt, MappingConfig *live, MappingLayer *layer, const uint8_t *data,
                  uint32_t size)
{
    CheckedMapping mapping;
    if (!check_blob(data, size, &mapping))
        return false;
    return load_checked(rt, live, layer, &mapping);
}
