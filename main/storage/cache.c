#include "cache.h"
#include "profile.h"
#include "records.h"
#include <string.h>

typedef struct {
    int16_t slot;
    uint16_t size;
    uint8_t dirty;
    struct {
        uint32_t delay;
        uint8_t slot;
    } pending;
    uint8_t data[MAPPING_CAPACITY];
} MappingCache;

static MappingCache cache = {.slot = -1};

static uint16_t crc16(const uint8_t *data, uint16_t size)
{
    uint16_t crc = 0xffff;
    for (uint16_t i = 0; i < size; ++i) {
        crc ^= (uint16_t)data[i] << 8;
        for (uint8_t j = 0; j < 8; ++j) {
            crc = (crc & 0x8000) ? (uint16_t)(crc << 1) ^ 0x1021 : crc << 1;
        }
    }
    return crc;
}

int check_mapping(const uint8_t *data, uint16_t size)
{
    if (!data || size < 8 || size > MAPPING_CAPACITY)
        return MAP_SIZE;
    uint16_t length = data[0] | data[1] << 8;
    if (length != size)
        return MAP_SIZE;
    if (data[4] != 'X' || data[5] != 'M' || data[6] != 'U' || data[7] != 'L')
        return MAP_INVALID;
    uint16_t crc = data[2] | data[3] << 8;
    return crc != crc16(data + MAPPING_HEADER, size - MAPPING_HEADER);
}

int validate_mapping(const uint8_t *data, uint16_t size)
{
    int status = check_mapping(data, size);
    if (status)
        return status;
    unsigned length;
    int rc = convert_mapping(data + MAPPING_HEADER, size - MAPPING_HEADER,
                             NULL, MAPPING_PAYLOAD, &length);
    if (rc < 0)
        return rc == -2 ? MAP_CONVERSION : MAP_SIZE;
    return MAP_OK;
}

uint8_t cache_active(void)
{
    return cache.slot >= 0;
}

uint8_t cache_dirty(void)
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

uint8_t *cache_data(void)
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

int cache_resize(uint8_t slot, uint16_t size)
{
    if (cache.slot < 0 || (uint8_t)cache.slot != slot || !size || size > MAPPING_CAPACITY)
        return MAP_SIZE;
    cache.size = size;
    cache.dirty = 1;
    return MAP_OK;
}

static void flush(uint8_t slot)
{
    if (cache.slot < 0 || !cache.size)
        return;
    if (write_blob(KEY_MAPPING + slot, cache.data, cache.size) == 0) {
        cache.dirty = 0;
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

static int upgrade(uint16_t *size)
{
    unsigned length;
    uint8_t *payload = cache.data + MAPPING_HEADER;
    int rc = convert_mapping(payload, *size - MAPPING_HEADER, payload, MAPPING_PAYLOAD, &length);
    if (rc < 0)
        return rc == -2 ? MAP_CONVERSION : MAP_SIZE;
    if (rc == 1) {
        seal_mapping(cache.data, length);
        *size = length + MAPPING_HEADER;
    }
    return MAP_OK;
}

int cache_load(uint8_t slot)
{
    uint16_t size = read_blob(KEY_MAPPING + slot, cache.data, sizeof(cache.data));
    if (!size || check_mapping(cache.data, size)) {
        const uint8_t *fallback = default_mapping(&size);
        if (!fallback || !size || size > sizeof(cache.data) || check_mapping(fallback, size)) {
            cache.slot = -1;
            cache.size = 0;
            return MAP_MISSING;
        }
        memcpy(cache.data, fallback, size);
        if (upgrade(&size)) {
            cache.slot = -1;
            cache.size = 0;
            return MAP_CONVERSION;
        }
        cache.slot = slot;
        cache.size = size;
        cache.dirty = 0;
        return MAP_OK;
    }
    int status = upgrade(&size);
    if (status) {
        cache.slot = -1;
        cache.size = 0;
        return status;
    }
    cache.slot = slot;
    cache.size = size;
    cache.dirty = 0;
    return MAP_OK;
}

int cache_select(uint8_t slot)
{
    if (cache.slot >= 0 && (uint8_t)cache.slot == slot)
        return cache.size ? MAP_OK : MAP_SIZE;
    return cache_load(slot);
}

int cache_replace(const uint8_t *data, uint16_t size)
{
    uint16_t length = size;
    int status = validate_mapping(data, size);
    if (status)
        return status;
    if (cache.slot >= 0 && cache.size == size && !memcmp(cache.data, data, size))
        return MAP_OK;
    memmove(cache.data, data, size);
    upgrade(&length);
    cache.size = length;
    cache.dirty = 1;
    return MAP_OK;
}
