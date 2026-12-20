#include "profile/cache.h"
#include "base/crc.h"
#include "profile/convert.h"
#include "profile/defaults.h"
#include "storage/records.h"
#include <string.h>

typedef struct {
    int16_t slot;
    uint16_t size;
    bool dirty;
    struct {
        uint32_t delay;
        uint8_t slot;
    } pending;
    uint8_t data[MAPPING_CAPACITY];
} MappingCache;

static MappingCache cache = {.slot = -1};

MapStatus check_mapping(const uint8_t *data, uint16_t size)
{
    if (!data || size < 8 || size > MAPPING_CAPACITY)
        return MAP_SIZE;
    uint16_t length = data[0] | data[1] << 8;
    if (length != size)
        return MAP_SIZE;
    if (data[4] != 'X' || data[5] != 'M' || data[6] != 'U' || data[7] != 'L')
        return MAP_INVALID;
    uint16_t crc = data[2] | data[3] << 8;
    return crc == crc16(data + MAPPING_HEADER, size - MAPPING_HEADER) ? MAP_OK : MAP_INVALID;
}

MapStatus validate_mapping(const uint8_t *data, uint16_t size)
{
    MapStatus status = check_mapping(data, size);
    if (status)
        return status;
    unsigned length;
    ConvertResult rc = convert_mapping(data + MAPPING_HEADER, size - MAPPING_HEADER, NULL,
                                       MAPPING_PAYLOAD, &length);
    if (rc < 0)
        return rc == CONVERT_BAD_GYRO ? MAP_CONVERSION : MAP_SIZE;
    return MAP_OK;
}

bool cache_active(void)
{
    return cache.slot >= 0;
}

bool cache_dirty(void)
{
    return cache.dirty;
}

uint8_t cache_slot(void)
{
    return cache.slot < 0 ? 0 : cache.slot;
}

uint16_t cache_size(void)
{
    return cache.size;
}

const uint8_t *cache_data(void)
{
    return cache.data;
}

uint8_t *cache_edit(void)
{
    return cache.data;
}

uint16_t cache_capacity(void)
{
    return MAPPING_CAPACITY;
}

void cache_invalidate(void)
{
    cache.slot = -1;
}

MapStatus cache_resize(uint8_t slot, uint16_t size)
{
    if (cache.slot < 0 || (uint8_t)cache.slot != slot || !size || size > MAPPING_CAPACITY)
        return MAP_SIZE;
    cache.size = size;
    cache.dirty = true;
    return MAP_OK;
}

static void flush(uint8_t slot)
{
    if (cache.slot < 0 || !cache.size)
        return;
    if (write_blob(KEY_MAPPING + slot, cache.data, cache.size) == 0) {
        cache.dirty = false;
        cache.pending.delay = 0;
    }
}

void cache_schedule(uint8_t slot, uint32_t delay)
{
    if (cache.pending.delay && cache.pending.slot != slot)
        flush(cache.pending.slot);
    if (!delay) {
        flush(slot);
        return;
    }
    cache.pending.slot = slot;
    cache.pending.delay = delay;
}

void cache_cancel(uint8_t slot)
{
    if (cache.pending.delay && cache.pending.slot == slot)
        cache.pending.delay = 0;
}

void cache_tick(uint32_t elapsed)
{
    if (!cache.pending.delay)
        return;
    if (cache.pending.delay > elapsed) {
        cache.pending.delay -= elapsed;
        return;
    }
    cache.pending.delay = 0;
    flush(cache.pending.slot);
}

void seal_mapping(uint8_t *data, uint16_t length)
{
    if (!data)
        return;
    uint16_t size = length + MAPPING_HEADER;
    data[0] = size;
    data[1] = size >> 8;
    uint16_t crc = crc16(data + MAPPING_HEADER, length);
    data[2] = crc;
    data[3] = crc >> 8;
}

static MapStatus upgrade(uint16_t *size)
{
    unsigned length;
    uint8_t *payload = cache.data + MAPPING_HEADER;
    ConvertResult rc =
        convert_mapping(payload, *size - MAPPING_HEADER, payload, MAPPING_PAYLOAD, &length);
    if (rc < 0)
        return rc == CONVERT_BAD_GYRO ? MAP_CONVERSION : MAP_SIZE;
    if (rc == CONVERT_UPGRADED) {
        seal_mapping(cache.data, length);
        *size = length + MAPPING_HEADER;
    }
    return MAP_OK;
}

/* The cache holds nothing usable: no slot owns it. */
static MapStatus cache_drop(MapStatus status)
{
    cache.slot = -1;
    cache.size = 0;
    return status;
}

/* The checked and upgraded bytes in the cache become the mapping of `slot`. */
static MapStatus cache_adopt(uint8_t slot, uint16_t size)
{
    cache.slot = slot;
    cache.size = size;
    cache.dirty = false;
    return MAP_OK;
}

MapStatus cache_load(uint8_t slot)
{
    uint16_t size = read_blob(KEY_MAPPING + slot, cache.data, sizeof(cache.data));
    if (!size || check_mapping(cache.data, size)) {
        const uint8_t *fallback = default_mapping(&size);
        if (!fallback || !size || size > sizeof(cache.data) || check_mapping(fallback, size))
            return cache_drop(MAP_MISSING);
        memcpy(cache.data, fallback, size);
        if (upgrade(&size))
            return cache_drop(MAP_CONVERSION);
        return cache_adopt(slot, size);
    }
    MapStatus status = upgrade(&size);
    if (status)
        return cache_drop(status);
    return cache_adopt(slot, size);
}

MapStatus cache_select(uint8_t slot)
{
    if (cache.slot >= 0 && (uint8_t)cache.slot == slot)
        return cache.size ? MAP_OK : MAP_SIZE;
    return cache_load(slot);
}

bool cache_header(uint8_t slot, uint8_t out[MAPPING_HEADER])
{
    if (cache_active() && cache_slot() == slot && cache.size >= MAPPING_HEADER) {
        memcpy(out, cache.data, MAPPING_HEADER);
        return true;
    }
    return read_blob(KEY_MAPPING + slot, out, MAPPING_HEADER) >= MAPPING_HEADER;
}

MapStatus cache_replace(const uint8_t *data, uint16_t size)
{
    uint16_t length = size;
    MapStatus status = validate_mapping(data, size);
    if (status)
        return status;
    if (cache.slot >= 0 && cache.size == size && !memcmp(cache.data, data, size))
        return MAP_OK;
    memmove(cache.data, data, size);
    upgrade(&length);
    cache.size = length;
    cache.dirty = true;
    return MAP_OK;
}
