#include "mapping/validate.h"
#include "mapping/format.h"
#include "mapping/layer.h"
#include <stdbool.h>

static bool validate_action(const uint8_t *action, uint8_t *used, uint8_t layers, bool zone)
{
    switch (action[0]) {
        case ACTION_BUTTON:
            return action[1] < GAMEPAD_KEYS;
        case ACTION_KEY:
            return action[1] != UINT8_MAX || action[2] != 0;
        case ACTION_MOUSE:
            return action[1] < 8;
        case ACTION_TURBO: {
            if (action[1] >= 14)
                return false;
            uint16_t interval = read_u16(action + 2);
            return interval && interval <= UINT16_MAX / 10;
        }
        case ACTION_SHIFT:
        case ACTION_LAYER:
            return !zone && action[1] < layers;
        case ACTION_MACRO:
            used[action[1] >> 3] |= 1u << (action[1] & 7);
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

static bool validate_bindings(const uint8_t *key, uint8_t *used, uint8_t layers)
{
    uint8_t count = key[1];
    if (key[0] >= KEY_COUNT || !count || count > XMUL_MAX_BINDINGS)
        return false;
    for (uint8_t i = 0; i < count; ++i) {
        const uint8_t *binding = key + XMUL_ACTIVATOR + i * sizeof(BindingAction);
        if (binding[0] > ON_TOGGLE || !validate_action(binding + 1, used, layers, false))
            return false;
    }
    return true;
}

/* Steps are in time order and cannot start a macro, a turbo or a layer change. */
static bool validate_steps(const uint8_t *macro, uint8_t *used, uint8_t layers)
{
    uint16_t previous = 0;
    for (uint8_t i = 0; i < macro[4]; ++i) {
        const uint8_t *step = macro + XMUL_MACRO + i * (sizeof(Action) + 3);
        if (step[0] > 1 || !validate_action(step + 1, used, layers, false))
            return false;
        uint16_t time = read_u16(step + 1 + sizeof(Action));
        if (time < previous)
            return false;
        previous = time;

        uint8_t type = step[1];
        if (type == ACTION_MACRO || type == ACTION_TURBO || type == ACTION_SHIFT ||
            type == ACTION_LAYER)
            return false;
    }
    return true;
}

static bool validate_zones(const uint8_t *zones, uint8_t count, bool stick, uint8_t *used,
                           uint8_t layers)
{
    unsigned header = stick ? 3 : 2;
    for (uint8_t i = 0; i < count; ++i) {
        const uint8_t *zone = zones + i * (header + sizeof(Action));
        if (zone[0] >= zone[1] || (stick && zone[2] >= XMUL_STICK_ZONES) ||
            !validate_action(zone + header, used, layers, true))
            return false;
    }
    return true;
}

/* The sets of macro IDs a layer defines and uses. An ID is any byte, also one
 * above 15, so each set is a bitmap over all 256. */
typedef struct {
    uint8_t defined[32], used[32];
} MacroIds;

static bool validate_macro(const uint8_t *macro, MacroIds *ids, uint8_t layers)
{
    uint8_t id = macro[0];
    uint8_t bit = 1u << (id & 7);
    if ((ids->defined[id >> 3] & bit) || macro[1] > 3 || macro[4] > XMUL_MAX_STEPS)
        return false;
    ids->defined[id >> 3] |= bit;
    return validate_steps(macro, ids->used, layers);
}

static bool validate_trigger(const TriggerSection *trigger, uint8_t *used, uint8_t layers)
{
    if (trigger->enabled > 1)
        return false;
    /* An enabled trigger has between one and four zones. */
    return !trigger->enabled ||
           (trigger->zones && validate_zones(trigger->zones, trigger->count, false, used, layers));
}

static bool validate_stick(const StickSection *stick, uint8_t *used, uint8_t layers)
{
    if (stick->enabled > 1)
        return false;
    if (!stick->enabled)
        return true;
    uint8_t mode = stick->table[0], count = stick->table[1];
    if (mode > 2 || !count || count > XMUL_STICK_ZONES)
        return false;
    return validate_zones(stick->table + 2, count, true, used, layers);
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
        const uint8_t *key = take_activator(cursor, XMUL_LAST_VERSION);
        if (!key || !validate_bindings(key, ids.used, layers))
            return false;
    }
    for (uint16_t i = 0; i < header.macros; ++i) {
        const uint8_t *macro = take_macro(cursor, XMUL_LAST_VERSION);
        if (!macro || !validate_macro(macro, &ids, layers))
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
