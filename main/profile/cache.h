#ifndef MAIN_CACHE_H
#define MAIN_CACHE_H

#include "mapping/format.h"
#include <stdint.h>

enum {
    MAP_OK = 0,
    MAP_INVALID = 1,
    MAP_SIZE = 2,
    MAP_CONVERSION = 3,
    MAP_MISSING = 32,
};

/* What convert_mapping() made of a payload. */
typedef enum {
    CONVERT_UNCHANGED = 0,  /* nothing to upgrade; *written is the length given */
    CONVERT_UPGRADED = 1,   /* XMUL 10 is in out; *written is its length */
    CONVERT_MALFORMED = -1, /* not a well-formed XMUL payload */
    CONVERT_BAD_GYRO = -2,  /* the legacy gyro record has no XMUL 10 form */
    CONVERT_NO_ROOM = -3,   /* the upgraded payload exceeds the capacity */
} ConvertResult;

/* Upgrades an XMUL 6 to 9 payload that maps tilt to a stick. out may be NULL
 * to measure, or source to convert in place. Returns a ConvertResult. */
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
