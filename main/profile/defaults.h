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

const void *default_mapping(uint16_t *size);
const void *default_global(uint16_t *size);
const void *default_mode(uint16_t *size);
const void *default_slot(uint16_t *size);
const void *default_audio(uint16_t *size);

#endif
