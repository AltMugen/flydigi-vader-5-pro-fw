#ifndef MAIN_PROFILE_H
#define MAIN_PROFILE_H

#include <stdint.h>

/* On-flash records use little-endian values, including the unaligned report rate. */
typedef struct __attribute__((packed)) {
    uint8_t reserved[3];
    uint8_t sleep_minutes;
    uint8_t quick_switch;
    uint8_t options[2];
    char name[32];
    uint8_t auto_center;
    uint8_t local_mapping;
    uint16_t report_hz;
    uint8_t stick_bits;
    uint8_t suppress_trace;
    uint16_t trace_flags;
    uint8_t third_party;
    uint8_t pairing[3], reserved_pairing;
    uint8_t xinput_home;
    uint8_t extra[27];
} GlobalConfig;

typedef struct __attribute__((packed)) {
    char magic[4] __attribute__((nonstring));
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

#define DEFAULT_LIGHTING                                                                           \
    {                                                                                              \
        .length = sizeof(DefaultLighting),                                                         \
        .crc = 0x8f62,                                                                             \
        .header = {"LGHT", 2, 4, 0x0135},                                                          \
        .mode = 5,                                                                                 \
        .brightness = 80,                                                                          \
        .speed = 50,                                                                               \
        .checksum = 135,                                                                           \
    }

const void *default_mapping(uint16_t *size);
const void *default_lighting(uint8_t model, uint16_t *size);
const void *model_lighting(uint8_t model, uint16_t *size);
const void *default_global(uint16_t *size);
const void *default_mode(uint16_t *size);
const void *default_slot(uint16_t *size);
const void *default_audio(uint16_t *size);

#endif
