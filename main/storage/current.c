#include "current.h"
#include "cache.h"
#include "records.h"
#include "state.h"
#include <string.h>

uint16_t read_default(uint8_t key, uint8_t *out, uint16_t capacity)
{
    uint16_t size = 0;
    const void *record;
    if (!out || !capacity)
        return 0;
    switch (key) {
    case KEY_MAPPING ... KEY_LIGHTING - 1:
        record = default_mapping(&size);
        break;
    case KEY_LIGHTING ... KEY_SLOT - 1:
        record = default_lighting(device.model, &size);
        break;
    case KEY_AUDIO ... KEY_MODE - 1:
        record = default_audio(&size);
        break;
    case KEY_GLOBAL:
        record = default_global(&size);
        break;
    default:
        return 0;
    }
    if (!record || !size || size > capacity)
        return 0;
    memcpy(out, record, size);
    return size;
}

uint8_t mapping_active(void)
{
    return cache_active() != 0;
}

uint8_t mapping_slot(void)
{
    return cache_slot();
}

uint8_t *mapping_data(void)
{
    return cache_data();
}

uint16_t mapping_size(void)
{
    return cache_size();
}

uint8_t mapping_header(uint8_t slot, uint8_t *out)
{
    if (cache_active() && cache_slot() == slot && cache_size() >= MAPPING_HEADER) {
        const uint8_t *data = cache_data();
        out[0] = data[0];
        out[1] = data[1];
        out[2] = data[2];
        out[3] = data[3];
        return MAPPING_HEADER;
    }
    return read_blob(KEY_MAPPING + slot, out, MAPPING_HEADER) >= MAPPING_HEADER ?
           MAPPING_HEADER : 0;
}
