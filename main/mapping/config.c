#include "layer.h"
#include "errors.h"
#include <stdio.h>

MappingConfig mapping_config;
MappingLayer layer;

int check_config(const uint8_t *data, uint32_t size)
{
    if (size < 16) {
        printf(error_config_short, 16);
        return 0;
    }
    if (memcmp(data, "XMUL", 4)) {
        puts(error_magic);
        return 0;
    }
    uint8_t version = data[4];
    if (version < 5 || version > 10) {
        printf(error_version, version, 5, 10);
        return 0;
    }
    if (version == 10) {
        if (data[5] || data[6] || data[7])
            return 0;
        return validate_actions(data, size);
    }
    return 1;
}

static uint8_t next_trigger;
static TriggerZone trigger_zones[32][4];

const TriggerZone *index_triggers(const uint8_t *data, uint8_t count, uint8_t width)
{
    if (!count || count > 4)
        return NULL;
    TriggerZone *zones = trigger_zones[next_trigger++ % 32];
    memset(zones, 0, sizeof trigger_zones[0]);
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
    memset(layer.macro_index, 0, sizeof layer.macro_index);
    for (int i = 0; i < KEY_COUNT; ++i) {
        layer.keys[i].flags = 0;
        layer.keys[i].consumed = 0;
    }
}

int select_layer(uint8_t id)
{
    if (id >= mapping_config.layer_count) {
        printf(error_layer_id, id, mapping_config.layer_count - 1);
        return 0;
    }
    int ok = rebuild_layer(id);
    if (!ok) {
        printf(error_layer_index, id);
        return 0;
    }
    return ok;
}
