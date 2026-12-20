#ifndef MAIN_LIGHTING_RECORD_H
#define MAIN_LIGHTING_RECORD_H

#include <stdint.h>

/* The lighting record as flash and the host carry it. */

typedef struct __attribute__((packed)) {
    char magic[4];
    uint16_t version;
    uint32_t size;
    uint16_t checksum;
} LightHeader;

/* How the lights move. It is the first byte of a record's body. */
typedef enum {
    LIGHT_OFF,
    LIGHT_SOLID,
    LIGHT_PULSE,
    LIGHT_FADE,
    LIGHT_RAINBOW,
    LIGHT_GRADIENT,
} LightMode;

typedef struct {
    uint16_t length;
    uint16_t crc;
    LightHeader header;
    uint8_t mode; /* a LightMode */
    uint8_t brightness, speed, vibration;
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
        .mode = LIGHT_GRADIENT,                                                                    \
        .brightness = 80,                                                                          \
        .speed = 50,                                                                               \
        .checksum = 135,                                                                           \
    }

/* The app includes this header for the presets and the live copy too. */
#include "lighting/live.h"
#include "lighting/presets.h"

#endif
