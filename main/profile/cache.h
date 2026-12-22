#ifndef MAIN_PROFILE_CACHE_H
#define MAIN_PROFILE_CACHE_H

#include "mapping/format.h"
#include <stdbool.h>
#include <stdint.h>

/* What a check of a mapping record or a change of the cache came to. */
typedef enum {
    MAP_OK = 0,
    MAP_INVALID = 1,    /* no XMUL magic, or the CRC does not match */
    MAP_SIZE = 2,       /* the length is out of range or is not the one in the envelope */
    MAP_CONVERSION = 3, /* the legacy gyro record has no XMUL 10 form */
    MAP_REFUSED = 4,    /* the engine cannot run it */
    MAP_MISSING = 32,   /* neither the slot nor the factory mapping is usable */
} MapStatus;

/* The mapping record as flash keeps it: an envelope of length and CRC-16,
 * then the XMUL payload. check_mapping() tests the envelope and the magic,
 * and seal_mapping() writes the envelope for a payload of `length` bytes. */
MapStatus check_mapping(const uint8_t *data, uint16_t size);
void seal_mapping(uint8_t *data, uint16_t length);

/* The one mapping record held in RAM, and the slot it belongs to. */
bool cache_active(void);
bool cache_dirty(void);
uint8_t cache_slot(void);
uint16_t cache_size(void);
const uint8_t *cache_data(void);
/* The same bytes, for a change made in place. cache_resize() ends the change:
 * it sets the new size and marks the cache dirty. */
uint8_t *cache_edit(void);
uint16_t cache_capacity(void);
/* The envelope of a slot's mapping: its length and its CRC-16, as the cache
 * holds it or else from flash. False when the slot has no mapping. */
bool cache_header(uint8_t slot, uint8_t out[MAPPING_HEADER]);
void cache_invalidate(void);
MapStatus cache_resize(uint8_t slot, uint16_t size);
void cache_schedule(uint8_t slot, uint32_t delay);
void cache_cancel(uint8_t slot);
void cache_tick(uint32_t elapsed);
/* The slot's mapping from flash, or the default one if the slot has none that
 * the engine can run. */
MapStatus cache_load(uint8_t slot);
MapStatus cache_select(uint8_t slot);
/* Puts a record from the host in place of the one in the cache. One that the
 * engine cannot run is refused, and then the cache is as it was. A record of
 * an old version is upgraded in `data` first, which has room for
 * MAPPING_CAPACITY bytes. */
MapStatus cache_replace(uint8_t *data, uint16_t size);

#endif
