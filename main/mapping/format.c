#include "mapping/format.h"

const XmulHeader *xmul_open(const uint8_t *data, unsigned size)
{
    if (size < sizeof(XmulHeader) || memcmp(data, XMUL_MAGIC, sizeof(XMUL_MAGIC) - 1) != 0)
        return NULL;
    return (const XmulHeader *)data;
}

bool take_layer(Cursor *cursor, LayerHeader *header)
{
    const XmulLayer *stored = (const XmulLayer *)take(cursor, sizeof(XmulLayer));
    if (!stored)
        return false;
    header->id = stored->id;
    header->mode = stored->mode;
    header->activators = stored->activators;
    header->macros = stored->macros;
    return true;
}

bool take_action(Cursor *cursor, unsigned width, Action *action)
{
    const uint8_t *bytes = take(cursor, width);
    if (!bytes)
        return false;
    memset(action, 0, sizeof *action);
    memcpy(action, bytes, width);
    return true;
}

const XmulActivator *open_activator(Cursor *cursor, unsigned version, Cursor *bindings)
{
    const XmulActivator *record = (const XmulActivator *)take(cursor, sizeof(XmulActivator));
    if (!record || !take_part(cursor, record->count * (1 + action_size(version)), bindings))
        return NULL;
    return record;
}

const XmulMacro *open_macro(Cursor *cursor, unsigned version, Cursor *steps)
{
    const XmulMacro *record = (const XmulMacro *)take(cursor, sizeof(XmulMacro));
    if (!record || !take_part(cursor, record->steps * (1 + action_size(version) + 2), steps))
        return NULL;
    return record;
}

const uint8_t *take_activator(Cursor *cursor, unsigned version)
{
    Cursor bindings;
    return (const uint8_t *)open_activator(cursor, version, &bindings);
}

const uint8_t *take_macro(Cursor *cursor, unsigned version)
{
    Cursor steps;
    return (const uint8_t *)open_macro(cursor, version, &steps);
}

static bool take_trigger(Cursor *cursor, unsigned version, TriggerSection *section)
{
    TriggerSection found = {0};
    if (!take_u8(cursor, &found.enabled))
        return false;
    if (found.enabled) {
        if (!take_u8(cursor, &found.count))
            return false;
        if (found.count && found.count <= XMUL_MAX_TRIGGER_ZONES &&
            !take_part(cursor, found.count * (2 + action_size(version)), &found.zones))
            return false;
    }
    if (section)
        *section = found;
    return true;
}

static bool take_stick(Cursor *cursor, unsigned version, StickSection *section)
{
    StickSection found = {0};
    if (!take_u8(cursor, &found.enabled))
        return false;
    if (found.enabled) {
        if (!take_u8(cursor, &found.mode) || !take_u8(cursor, &found.count) ||
            !take_part(cursor, XMUL_STICK_ZONES * (3 + action_size(version)), &found.zones))
            return false;
    }
    if (section)
        *section = found;
    return true;
}

bool take_zones(Cursor *cursor, unsigned version, ZoneSections *zones)
{
    return take_trigger(cursor, version, zones ? &zones->trigger[0] : NULL) &&
           take_trigger(cursor, version, zones ? &zones->trigger[1] : NULL) &&
           take_stick(cursor, version, zones ? &zones->stick[0] : NULL) &&
           take_stick(cursor, version, zones ? &zones->stick[1] : NULL);
}

bool skip_layer(Cursor *cursor, unsigned version)
{
    LayerHeader header;
    if (!take_layer(cursor, &header))
        return false;
    for (uint16_t i = 0; i < header.activators; ++i)
        if (!take_activator(cursor, version))
            return false;
    for (uint16_t i = 0; i < header.macros; ++i)
        if (!take_macro(cursor, version))
            return false;
    return !xmul_has_zones(version) || take_zones(cursor, version, NULL);
}
