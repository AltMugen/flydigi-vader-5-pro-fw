#include "profile/defaults.h"
#include "profile/global_config.h"
#include "system/modes.h"
#include "system/pairing.h"
#include <stddef.h>

/* The factory mapping as it sits in flash: one XMUL v8 slot with an empty
 * layer, then the nine curve records. A line is one record. */
#define LE16(x)   ((x) & 255), ((x) >> 8)
#define LINEAR(x) x, 0, 255, 255, 0, 0, 0, 0, 0, 0, 0
/* clang-format off */
static const uint8_t mapping[] = {
    /* Envelope: the size of the whole record and the CRC-16 of what follows. */
    LE16(182), LE16(0x2510),
    /* Global header: version 8, the slot count and the press thresholds. */
    'X', 'M', 'U', 'L', 8, 0, 0, 0, 1, 0, 0, 0, LE16(300), LE16(400), 0, 0, 0, 0, 0, 0, 0, 0,
    /* Slot header: the layer count. */
    1, 0, 0, 0,
    /* Layer 0: no activators and no macros, the four analog zones disabled. */
    0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0,
    /* Curve records: tag, length, body. */
    1, 12, LINEAR(13), 0, /* sticks */
    2, 12, LINEAR(13), 0,
    3, 11, LINEAR(0), /* triggers */
    4, 11, LINEAR(0),
    5, 24, LINEAR(0), 0, 0, 0, 4, 0, 255, 0, 255, 0, 255, 1, 2, 32, /* gyro */
    6, 12, 0, LINEAR(0), /* trigger vibration */
    7, 12, 0, LINEAR(0),
    8, 12, 1, 0, 76, 255, 153, 2, 55, 98, 132, 126, 0, 0, /* grips */
    9, 12, 1, 0, 97, 255, 194, 2, 85, 142, 175, 172, 0, 0,
    255, 0, /* end of the mapping */
};
/* clang-format on */
_Static_assert(sizeof(mapping) == 182, "wrapped mapping record");

static const GlobalConfig global = {
    .sleep_minutes = 15,
    .auto_center = 1,
    .report_hz = 1000,
    .stick_bits = 10,
    .pairing = {PAIR_REQUESTED, PAIR_REQUESTED, PAIR_REQUESTED},
    .reserved_pairing = 2,
    .xinput_home = 1,
};

static const uint8_t mode = CONNECTION_DONGLE;
static const uint8_t slot = 0;
static const uint8_t audio[32] = {
    2, 2, 0, 64, 1, 0, 0, 0, 0, 0, 0, 0, 2, 0, 64, 1, 0, 0, 0, 0, 0, 0, 0, 1, 64, 1, 64,
};

const void *default_mapping(uint16_t *size)
{
    if (size)
        *size = sizeof(mapping);
    return mapping;
}

const void *default_global(uint16_t *size)
{
    if (size)
        *size = sizeof(global);
    return &global;
}

const void *default_mode(uint16_t *size)
{
    if (size)
        *size = sizeof(mode);
    return &mode;
}

const void *default_slot(uint16_t *size)
{
    if (size)
        *size = sizeof(slot);
    return &slot;
}

const void *default_audio(uint16_t *size)
{
    if (size)
        *size = sizeof(audio);
    return audio;
}
