#ifndef MAIN_PROFILE_GLOBAL_CONFIG_H
#define MAIN_PROFILE_GLOBAL_CONFIG_H

#include <stdint.h>

/* The record of settings that hold for every slot. On-flash records use
 * little-endian values, including the unaligned report rate. */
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

_Static_assert(sizeof(GlobalConfig) == 80, "global configuration");

#endif
