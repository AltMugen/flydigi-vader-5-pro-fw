#include "profile/cache.h"
#include "base/crc.h"
#include "base/trace.h"
#include "mapping/config.h"
#include "profile/convert.h"
#include "profile/defaults.h"
#include "storage/records.h"
#include <string.h>

/* A mapping record as flash keeps it. */
typedef struct __attribute__((packed)) {
    uint16_t size; /* of the whole record */
    uint16_t crc;  /* CRC-16 of the payload */
    uint8_t payload[];
} MappingRecord;

_Static_assert(sizeof(MappingRecord) == MAPPING_HEADER, "mapping record envelope");

/* The shortest record that has an envelope and the XMUL magic. */
enum { MAGIC_SIZE = sizeof(XMUL_MAGIC) - 1, MAPPING_MIN = MAPPING_HEADER + MAGIC_SIZE };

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
    if (size < MAPPING_MIN || size > MAPPING_CAPACITY)
        return MAP_SIZE;
    const MappingRecord *record = (const void *)data;
    if (record->size != size)
        return MAP_SIZE;
    if (memcmp(record->payload, XMUL_MAGIC, MAGIC_SIZE) != 0)
        return MAP_INVALID;
    return record->crc == crc16(record->payload, size - MAPPING_HEADER) ? MAP_OK : MAP_INVALID;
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
    if (write_blob(KEY_MAPPING + slot, cache.data, cache.size)) {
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
    MappingRecord *record = (void *)data;
    record->size = length + MAPPING_HEADER;
    record->crc = crc16(record->payload, length);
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

static MapStatus load_default(uint8_t slot)
{
    uint16_t size;
    const uint8_t *fallback = default_mapping(&size);
    if (!size || size > sizeof(cache.data) || check_mapping(fallback, size))
        return cache_drop(MAP_MISSING);
    memcpy(cache.data, fallback, size);
    if (upgrade(&size))
        return cache_drop(MAP_CONVERSION);
    return cache_adopt(slot, size);
}

/* cache_replace() accepts some mappings that the engine refuses, and they get
 * to flash. Such a one would leave the controller without any mapping after a
 * restart, so the default takes its place. The record in flash stays. */
MapStatus cache_load(uint8_t slot)
{
    uint16_t size = read_blob(KEY_MAPPING + slot, cache.data, sizeof(cache.data));
    if (!size || check_mapping(cache.data, size))
        return load_default(slot);
    MapStatus status = upgrade(&size);
    if (status)
        return cache_drop(status);
    if (!can_load_mapping(cache.data + MAPPING_HEADER, size - MAPPING_HEADER)) {
        trace_log("mbx Mp RlFail load");
        return load_default(slot);
    }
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
