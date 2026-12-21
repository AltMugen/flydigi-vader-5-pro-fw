#include "mapping/validate.h"
#include "base/bytes.h"
#include "mapping/layer.h"
#include <stdbool.h>

static bool validate_action(const Action *action, uint8_t *used, uint8_t layers, bool zone)
{
    switch (action->type) {
        case ACTION_BUTTON:
            return action->code < GAMEPAD_KEYS;
        case ACTION_KEY:
            return action->keycode != UINT8_MAX || action->modifiers != 0;
        case ACTION_MOUSE:
            return action->code < 8;
        case ACTION_TURBO: {
            if (action->code >= 14)
                return false;
            uint16_t interval = action->value | (action->extra << 8);
            return interval && interval <= UINT16_MAX / 10;
        }
        case ACTION_SHIFT:
        case ACTION_LAYER:
            return !zone && action->target < layers;
        case ACTION_MACRO:
            used[action->target >> 3] |= 1u << (action->target & 7);
            return true;
        case ACTION_MEDIA:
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

static bool validate_bindings(const XmulActivator *key, Cursor *bindings, uint8_t *used,
                              uint8_t layers)
{
    if (key->source >= KEY_COUNT || !key->count || key->count > XMUL_MAX_BINDINGS)
        return false;
    for (uint8_t i = 0; i < key->count; ++i) {
        BindingAction binding;
        if (!take_u8(bindings, &binding.when) ||
            !take_action(bindings, sizeof binding.action, &binding.action))
            return false;
        if (binding.when > ON_TOGGLE || !validate_action(&binding.action, used, layers, false))
            return false;
    }
    return true;
}

/* Steps are in time order and cannot start a macro, a turbo or a layer change. */
static bool validate_steps(const XmulMacro *macro, Cursor *steps, uint8_t *used, uint8_t layers)
{
    uint16_t previous = 0;
    for (uint8_t i = 0; i < macro->steps; ++i) {
        MacroStep step;
        if (!take_u8(steps, &step.event) || !take_action(steps, sizeof step.action, &step.action) ||
            !take_u16(steps, &step.time))
            return false;
        if (step.event > 1 || !validate_action(&step.action, used, layers, false))
            return false;
        if (step.time < previous)
            return false;
        previous = step.time;

        uint8_t type = step.action.type;
        if (type == ACTION_MACRO || type == ACTION_TURBO || type == ACTION_SHIFT ||
            type == ACTION_LAYER)
            return false;
    }
    return true;
}

/* The first `count` zones of a section. A stick zone has a sector after its
 * bounds, a trigger zone does not. */
static bool validate_zones(Cursor zones, uint8_t count, bool stick, uint8_t *used, uint8_t layers)
{
    for (uint8_t i = 0; i < count; ++i) {
        StickZone zone = {0};
        if (!take_u8(&zones, &zone.low) || !take_u8(&zones, &zone.high) ||
            (stick && !take_u8(&zones, &zone.sector)) ||
            !take_action(&zones, sizeof zone.action, &zone.action))
            return false;
        if (zone.low >= zone.high || zone.sector >= XMUL_STICK_ZONES ||
            !validate_action(&zone.action, used, layers, true))
            return false;
    }
    return true;
}

/* The sets of macro IDs a layer defines and uses. An ID is any byte, also one
 * above 15, so each set is a bitmap over all 256. */
typedef struct {
    uint8_t defined[32], used[32];
} MacroIds;

static bool validate_macro(const XmulMacro *macro, Cursor *steps, MacroIds *ids, uint8_t layers)
{
    uint8_t id = macro->id;
    uint8_t bit = 1u << (id & 7);
    if ((ids->defined[id >> 3] & bit) || macro->mode > 3 || macro->steps > XMUL_MAX_STEPS)
        return false;
    ids->defined[id >> 3] |= bit;
    return validate_steps(macro, steps, ids->used, layers);
}

static bool validate_trigger(const TriggerSection *trigger, uint8_t *used, uint8_t layers)
{
    if (trigger->enabled > 1)
        return false;
    if (!trigger->enabled)
        return true;
    /* An enabled trigger has between one and four zones. */
    if (!trigger->count || trigger->count > XMUL_MAX_TRIGGER_ZONES)
        return false;
    return validate_zones(trigger->zones, trigger->count, false, used, layers);
}

static bool validate_stick(const StickSection *stick, uint8_t *used, uint8_t layers)
{
    if (stick->enabled > 1)
        return false;
    if (!stick->enabled)
        return true;
    if (stick->mode > 2 || !stick->count || stick->count > XMUL_STICK_ZONES)
        return false;
    return validate_zones(stick->zones, stick->count, true, used, layers);
}

static bool validate_layer(Cursor *cursor, uint8_t id, uint8_t layers)
{
    MacroIds ids = {0};

    LayerHeader header;
    if (!take_layer(cursor, &header) || header.id != id)
        return false;
    if (header.activators > XMUL_MAX_ACTIVATORS || header.macros > XMUL_MAX_MACROS)
        return false;

    for (uint16_t i = 0; i < header.activators; ++i) {
        Cursor bindings;
        const XmulActivator *key = open_activator(cursor, XMUL_LAST_VERSION, &bindings);
        if (!key || !validate_bindings(key, &bindings, ids.used, layers))
            return false;
    }
    for (uint16_t i = 0; i < header.macros; ++i) {
        Cursor steps;
        const XmulMacro *macro = open_macro(cursor, XMUL_LAST_VERSION, &steps);
        if (!macro || !validate_macro(macro, &steps, &ids, layers))
            return false;
    }

    ZoneSections zones;
    if (!take_zones(cursor, XMUL_LAST_VERSION, &zones))
        return false;
    for (unsigned i = 0; i < 2; ++i)
        if (!validate_trigger(&zones.trigger[i], ids.used, layers))
            return false;
    for (unsigned i = 0; i < 2; ++i)
        if (!validate_stick(&zones.stick[i], ids.used, layers))
            return false;

    for (uint8_t i = 0; i < sizeof ids.used; ++i)
        if (ids.used[i] & (uint8_t)~ids.defined[i])
            return false;
    return true;
}

/* The last version validates the complete set of references in each layer
 * before loading any bindings, and its actions are always four bytes wide.
 * Something must follow the layers: the list of mappings that ends the blob. */
bool validate_actions(const uint8_t *data, uint32_t size)
{
    if (size < sizeof(XmulHeader))
        return false;
    const XmulHeader *header = (const XmulHeader *)data;
    if (header->slot_count != 1 || !header->layers || header->layers > XMUL_MAX_LAYERS)
        return false;

    uint8_t layers = header->layers;
    Cursor cursor = cursor_at(data + XMUL_LAYERS, size - XMUL_LAYERS);
    for (uint8_t id = 0; id < layers; ++id)
        if (!validate_layer(&cursor, id, layers))
            return false;
    return cursor.at < cursor.end;
}

/* This looks no further into the header than the two times, so it accepts a
 * blob that ends there. The loader asks for the whole header afterwards. */
enum { CHECKED_HEADER = offsetof(XmulHeader, policy) };

bool check_config(const uint8_t *data, uint32_t size)
{
    if (size < CHECKED_HEADER)
        return false;
    if (memcmp(data, XMUL_MAGIC, sizeof(XMUL_MAGIC) - 1) != 0)
        return false;
    uint8_t version = data[offsetof(XmulHeader, version)];
    if (!xmul_supported(version))
        return false;
    if (xmul_is_strict(version)) {
        const uint8_t *high = data + offsetof(XmulHeader, version_high);
        if (high[0] || high[1] || high[2])
            return false;
        return validate_actions(data, size);
    }
    return true;
}

/* Walk one layer and refuse counts beyond what the expanded layer holds. An
 * activator for a source past the last key fits: the loader steps over it. */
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
        if (!key || key->count > XMUL_MAX_BINDINGS)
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

/* Note where each layer starts and where the last one ends. The layers are
 * walked by all four bytes of the version, as the loader expands them. */
static bool locate_layers(CheckedMapping *checked)
{
    if (checked->layer_count > XMUL_MAX_LAYERS)
        return false;
    Cursor cursor = cursor_at(checked->data + XMUL_LAYERS, checked->size - XMUL_LAYERS);
    for (uint8_t i = 0; i < checked->layer_count; ++i) {
        checked->layers[i] = cursor.at;
        if (!layer_fits(&cursor, checked->version))
            return false;
    }
    checked->end = cursor.at - checked->data;
    return true;
}

bool check_blob(const uint8_t *data, uint32_t size, CheckedMapping *checked)
{
    if (!check_config(data, size))
        return false;
    /* A blob with no slot is refused. */
    const XmulHeader *header = xmul_open(data, size);
    if (!header || !header->slot_count)
        return false;

    CheckedMapping found = {
        .data = data,
        .size = size,
        .version = get_le32(data + offsetof(XmulHeader, version)),
        .layer_count = header->layers,
    };
    if (!locate_layers(&found))
        return false;
    *checked = found;
    return true;
}
