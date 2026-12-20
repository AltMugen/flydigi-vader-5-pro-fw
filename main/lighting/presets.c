#include "record.h"
#include <stddef.h>

/* These model-specific presets are bare LGHT records. */
typedef struct {
    LightHeader header;
    uint8_t mode, red, green, blue, brightness, vibration;
    uint16_t checksum;
} SolidLighting;

static const SolidLighting orange = {
    {{'L', 'G', 'H', 'T'}, 2, 6, 0x0137}, 1, 255, 30, 0, 100, 0, 0x0182};

static const SolidLighting coral = {
    {{'L', 'G', 'H', 'T'}, 2, 6, 0x0137}, 1, 255, 54, 60, 100, 0, 0x01d6};

const void *model_lighting(uint8_t model, uint16_t *size)
{
    if (model == 0x90) {
        if (size)
            *size = sizeof(orange);
        return &orange;
    }
    if (model == 0x91) {
        if (size)
            *size = sizeof(coral);
        return &coral;
    }
    if (size)
        *size = 0;
    return NULL;
}

_Static_assert(sizeof(DefaultLighting) == 22, "wrapped lighting record");

static const DefaultLighting common = DEFAULT_LIGHTING;

const void *default_lighting(uint8_t model, uint16_t *size)
{
    const void *preset = model_lighting(model, size);
    if (preset)
        return preset;
    if (size)
        *size = sizeof(common);
    return &common;
}
