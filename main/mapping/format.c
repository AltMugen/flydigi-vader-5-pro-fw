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

const uint8_t *take_activator(Cursor *cursor, unsigned version)
{
    const uint8_t *record = take(cursor, XMUL_ACTIVATOR);
    if (!record || !take(cursor, record[1] * (action_size(version) + 1)))
        return NULL;
    return record;
}

const uint8_t *take_macro(Cursor *cursor, unsigned version)
{
    const uint8_t *record = take(cursor, XMUL_MACRO);
    if (!record || !take(cursor, record[4] * (action_size(version) + 3)))
        return NULL;
    return record;
}

static bool take_trigger(Cursor *cursor, unsigned version, TriggerSection *section)
{
    TriggerSection found = {0};
    const uint8_t *enabled = take(cursor, 1);
    if (!enabled)
        return false;
    found.enabled = *enabled;
    if (found.enabled) {
        const uint8_t *count = take(cursor, 1);
        if (!count)
            return false;
        found.count = *count;
        if (found.count && found.count <= XMUL_MAX_TRIGGER_ZONES) {
            found.zones = take(cursor, found.count * (action_size(version) + 2));
            if (!found.zones)
                return false;
        }
    }
    if (section)
        *section = found;
    return true;
}

static bool take_stick(Cursor *cursor, unsigned version, StickSection *section)
{
    StickSection found = {0};
    const uint8_t *enabled = take(cursor, 1);
    if (!enabled)
        return false;
    found.enabled = *enabled;
    if (found.enabled) {
        found.table = take(cursor, 2 + XMUL_STICK_ZONES * (action_size(version) + 3));
        if (!found.table)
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
