#include "format.h"

_Bool take_layer(Cursor *cursor, LayerHeader *header)
{
    const uint8_t *data = take(cursor, XMUL_LAYER);
    if (!data)
        return 0;
    header->id = data[0];
    header->mode = data[1];
    header->activators = read_u16(data + 2);
    header->macros = read_u16(data + 4);
    return 1;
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

static _Bool take_trigger(Cursor *cursor, unsigned version, TriggerSection *section)
{
    const uint8_t *enabled = take(cursor, 1);
    if (!enabled)
        return 0;
    section->enabled = *enabled;
    section->count = 0;
    section->zones = NULL;
    if (!section->enabled)
        return 1;

    const uint8_t *count = take(cursor, 1);
    if (!count)
        return 0;
    section->count = *count;
    if (!section->count || section->count > XMUL_MAX_TRIGGER_ZONES)
        return 1;
    section->zones = take(cursor, section->count * (action_size(version) + 2));
    return section->zones != NULL;
}

static _Bool take_stick(Cursor *cursor, unsigned version, StickSection *section)
{
    const uint8_t *enabled = take(cursor, 1);
    if (!enabled)
        return 0;
    section->enabled = *enabled;
    section->table = NULL;
    if (!section->enabled)
        return 1;
    section->table = take(cursor, 2 + XMUL_STICK_ZONES * (action_size(version) + 3));
    return section->table != NULL;
}

_Bool take_zones(Cursor *cursor, unsigned version, ZoneSections *zones)
{
    return take_trigger(cursor, version, &zones->trigger[0]) &&
           take_trigger(cursor, version, &zones->trigger[1]) &&
           take_stick(cursor, version, &zones->stick[0]) &&
           take_stick(cursor, version, &zones->stick[1]);
}
