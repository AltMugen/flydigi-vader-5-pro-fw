#ifndef MAIN_LIGHTING_RECORD_H
#define MAIN_LIGHTING_RECORD_H

#include <stdint.h>

/* The lighting record as flash and the host carry it, its defaults, and the
 * copy of the selected slot's record that the animation is decoded from. */

typedef struct __attribute__((packed)) {
    char magic[4];
    uint16_t version;
    uint32_t size;
    uint16_t checksum;
} LightHeader;

typedef struct {
    uint16_t length;
    uint16_t crc;
    LightHeader header;
    uint8_t mode, brightness, speed, vibration;
    uint16_t checksum;
} DefaultLighting;

/* The common default: the moving gradient, wrapped as a stored record. The
 * CRC is crc16 over everything after it, the header's checksum is the sum of
 * the header bytes in front of it, and the last one is the sum of the body,
 * 5 + 80 + 50. */
#define DEFAULT_LIGHTING                                                                           \
    {                                                                                              \
        .length = sizeof(DefaultLighting),                                                         \
        .crc = 0x8f62,                                                                             \
        .header = {{'L', 'G', 'H', 'T'}, 2, 4, 0x0135},                                            \
        .mode = 5,                                                                                 \
        .brightness = 80,                                                                          \
        .speed = 50,                                                                               \
        .checksum = 135,                                                                           \
    }

/* The one copy of the common default, in presets.c. */
extern const DefaultLighting common_lighting;

/* The record a model starts with: its own preset, or the common default. */
const void *default_lighting(uint8_t model, uint16_t *size);
const void *model_lighting(uint8_t model, uint16_t *size);

enum { LIGHTING_CAPACITY = 256 };
const uint8_t *lighting_data(void);
uint16_t lighting_size(void);
/* Takes a record from the host. The common default stands for "whatever
 * this model starts with". */
void set_lighting(const void *record, uint16_t length, uint8_t model);
/* Loading from flash: the caller reads the stored record into the buffer
 * and says how long it was. An empty or default record becomes the model's
 * own. */
uint8_t *lighting_buffer(void);
void lighting_loaded(uint16_t length, uint8_t model);

#endif
