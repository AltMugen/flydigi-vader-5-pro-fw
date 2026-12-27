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
_Static_assert((int)MAPPING_HEADER == (int)BLOB_HEAD_SIZE,
               "cache_header() reads the heads that storage keeps in RAM");

/* The shortest record that has an envelope and the XMUL magic. */
enum { MAGIC_SIZE = sizeof(XMUL_MAGIC) - 1, MAPPING_MIN = MAPPING_HEADER + MAGIC_SIZE };

typedef struct {
    int16_t slot;
    uint16_t size;
    bool dirty;
    struct {
        uint32_t delay;
        uint8_t slot;
        uint8_t failures;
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
    cache.size = 0;
    cache.dirty = false;
    cache.pending.delay = 0;
    cache.pending.failures = 0;
}

MapStatus cache_resize(uint8_t slot, uint16_t size)
{
    if (cache.slot < 0 || (uint8_t)cache.slot != slot || !size || size > MAPPING_CAPACITY)
        return MAP_SIZE;
    cache.size = size;
    cache.dirty = true;
    return MAP_OK;
}

/* Finite automatic retries after a storage refusal. Retain the dirty
 * buffer if exhausted, so an explicit save can retry or reset can discard. */
enum { SAVE_RETRY_DELAY = 10000, SAVE_MAX_FAILURES = 3 };

static void flush(uint8_t slot)
{
    if (cache.slot != slot || !cache.size)
        return;
    if (write_blob(KEY_MAPPING + slot, cache.data, cache.size)) {
        cache.dirty = false;
        cache.pending.delay = 0;
        cache.pending.failures = 0;
    } else {
        cache.pending.slot = slot;
        if (cache.pending.failures < SAVE_MAX_FAILURES)
            ++cache.pending.failures;
        cache.pending.delay = cache.pending.failures < SAVE_MAX_FAILURES ? SAVE_RETRY_DELAY : 0;
    }
}

void cache_schedule(uint8_t slot, uint32_t delay)
{
    if (cache.slot != slot)
        return;
    /* Even an identical/default upload may request persistence for the
     * first time. Treat it as owned until that write has succeeded. */
    cache.dirty = true;
    if (!delay) {
        flush(slot);
        return;
    }
    cache.pending.slot = slot;
    cache.pending.delay = delay;
    cache.pending.failures = 0;
}

void cache_cancel(uint8_t slot)
{
    if (cache.pending.slot == slot) {
        cache.pending.delay = 0;
        cache.pending.failures = 0;
    }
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

/* Upgrades the record where it lies, in a buffer of MAPPING_CAPACITY bytes. */
static MapStatus upgrade(uint8_t *data, uint16_t *size)
{
    unsigned length;
    uint8_t *payload = data + MAPPING_HEADER;
    ConvertResult rc =
        convert_mapping(payload, *size - MAPPING_HEADER, payload, MAPPING_PAYLOAD, &length);
    if (rc < 0)
        return rc == CONVERT_BAD_GYRO ? MAP_CONVERSION : MAP_SIZE;
    if (rc == CONVERT_UPGRADED) {
        seal_mapping(data, length);
        *size = length + MAPPING_HEADER;
    }
    return MAP_OK;
}

/* The cache holds nothing usable: no slot owns it. */
static MapStatus cache_drop(MapStatus status)
{
    cache_invalidate();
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
    if (upgrade(cache.data, &size))
        return cache_drop(MAP_CONVERSION);
    return cache_adopt(slot, size);
}

/* Upgrades a checked record where it lies and asks whether the engine can run
 * the result. */
static MapStatus prepare(uint8_t *data, uint16_t *size)
{
    MapStatus status = upgrade(data, size);
    if (!status && !can_load_mapping(data + MAPPING_HEADER, *size - MAPPING_HEADER))
        status = MAP_REFUSED;
    return status;
}

/* The factory image and the first ones of this project write mappings to flash
 * that the engine refuses. Such a one would leave the controller without any
 * mapping, so the default takes its place. The record in flash stays. */
MapStatus cache_load(uint8_t slot)
{
    /* A failed outgoing flush leaves the only live copy here. Refuse
     * reload until a save succeeds or a reset explicitly invalidates it. */
    if (cache_active() && cache.dirty)
        return MAP_REFUSED;
    uint16_t size = read_blob(KEY_MAPPING + slot, cache.data, sizeof(cache.data));
    if (!size || check_mapping(cache.data, size))
        return load_default(slot);
    if (prepare(cache.data, &size)) {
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

/* The engine runs from the cache, so nothing goes there that it refuses. */
MapStatus cache_replace(uint8_t *data, uint16_t size)
{
    MapStatus status = check_mapping(data, size);
    if (!status)
        status = prepare(data, &size);
    if (status)
        return status;
    if (cache.slot >= 0 && cache.size == size && !memcmp(cache.data, data, size))
        return MAP_OK;
    memcpy(cache.data, data, size);
    cache.size = size;
    cache.dirty = true;
    return MAP_OK;
}
