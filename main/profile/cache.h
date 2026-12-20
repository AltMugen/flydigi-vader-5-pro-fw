#ifndef MAIN_CACHE_H
#define MAIN_CACHE_H

#include <stdint.h>

enum {
    MAPPING_CAPACITY = 4096,
    MAPPING_HEADER = 4,
    MAPPING_PAYLOAD = MAPPING_CAPACITY - MAPPING_HEADER,
};

enum {
    MAP_OK = 0,
    MAP_INVALID = 1,
    MAP_SIZE = 2,
    MAP_CONVERSION = 3,
    MAP_MISSING = 32,
};

int convert_mapping(const uint8_t *source, unsigned length, uint8_t *out, unsigned capacity,
                    unsigned *written);
int check_mapping(const uint8_t *data, uint16_t size);
int validate_mapping(const uint8_t *data, uint16_t size);
void seal_mapping(uint8_t *data, uint16_t length);

uint8_t cache_active(void);
uint8_t cache_dirty(void);
uint8_t cache_slot(void);
uint16_t cache_size(void);
uint8_t *cache_data(void);
uint16_t cache_capacity(void);
void cache_invalidate(void);
int cache_resize(uint8_t slot, uint16_t size);
void cache_schedule(uint8_t slot, uint32_t delay);
void cache_cancel(uint8_t slot);
void cache_tick(uint32_t elapsed);
int cache_load(uint8_t slot);
int cache_select(uint8_t slot);
int cache_replace(const uint8_t *data, uint16_t size);

#endif
