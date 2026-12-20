#include "defaults.h"
#include <stddef.h>

_Static_assert(sizeof(GlobalConfig) == 80, "global configuration");
_Static_assert(sizeof(DefaultLighting) == 22, "wrapped lighting record");

/* One XMUL v8 slot with an empty layer followed by the nine curve records. */
#define LE16(x)   ((x) & 255), ((x) >> 8)
#define LINEAR(x) x, 0, 255, 255, 0, 0, 0, 0, 0, 0, 0
static const uint8_t mapping[] = {
    LE16(182),  LE16(0x2510),
    'X',        'M',
    'U',        'L',
    8,          0,
    0,          0,
    1,          0,
    0,          0,
    LE16(300),  LE16(400), /* slot count and press thresholds */
    0,          0,
    0,          0,
    0,          0,
    0,          0,
    1,          0,
    0,          0, /* layer count */
    0,          0,
    0,          0,
    0,          0,
    0,          0,
    0,          0,
    0,          0, /* analog zones disabled */
    1,          12,
    LINEAR(13), 0, /* sticks */
    2,          12,
    LINEAR(13), 0,
    3,          11,
    LINEAR(0), /* triggers */
    4,          11,
    LINEAR(0),  5,
    24,         LINEAR(0), /* gyro */
    0,          0,
    0,          4,
    0,          255,
    0,          255,
    0,          255,
    1,          2,
    32,         6,
    12,         0,
    LINEAR(0), /* trigger vibration */
    7,          12,
    0,          LINEAR(0),
    8,          12,
    1,          0,
    76,         255,
    153,        2,
    55,         98,
    132,        126,
    0,          0, /* grips */
    9,          12,
    1,          0,
    97,         255,
    194,        2,
    85,         142,
    175,        172,
    0,          0,
    255,        0,
};
_Static_assert(sizeof(mapping) == 182, "wrapped mapping record");

static const DefaultLighting lighting = DEFAULT_LIGHTING;

static const GlobalConfig global = {
    .sleep_minutes = 15,
    .auto_center = 1,
    .report_hz = 1000,
    .stick_bits = 10,
    .pairing = {2, 2, 2},
    .reserved_pairing = 2,
    .xinput_home = 1,
};

static const uint8_t mode = 1;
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

const void *default_lighting(uint8_t model, uint16_t *size)
{
    const void *preset = model_lighting(model, size);
    if (preset)
        return preset;
    if (size)
        *size = sizeof(lighting);
    return &lighting;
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
