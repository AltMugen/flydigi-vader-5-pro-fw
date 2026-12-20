#include "lighting/presets.h"
#include "lighting/record.h"
#include <stddef.h>

/* The two models that start in a solid colour of their own. Which editions of
 * the controller report these numbers is not known, so they carry the name of
 * their colour. */
enum { ORANGE_MODEL = 0x90, CORAL_MODEL = 0x91 };

/* These model-specific presets are bare LGHT records. */
typedef struct {
    LightHeader header;
    uint8_t mode; /* a LightMode */
    uint8_t red, green, blue, brightness, vibration;
    uint16_t checksum;
} SolidLighting;

/* The header's checksum is the sum of the bytes in front of it, the one that
 * closes the record is the sum of the body's bytes. */
enum {
    SOLID_BODY_SIZE = 6,
    FULL_BRIGHTNESS = 100,
    HEADER_SUM = 'L' + 'G' + 'H' + 'T' + 2 + SOLID_BODY_SIZE,
};

#define SOLID_LIGHTING(r, g, b)                                                                    \
    {                                                                                              \
        .header = {{'L', 'G', 'H', 'T'}, 2, SOLID_BODY_SIZE, HEADER_SUM},                          \
        .mode = LIGHT_SOLID,                                                                       \
        .red = (r),                                                                                \
        .green = (g),                                                                              \
        .blue = (b),                                                                               \
        .brightness = FULL_BRIGHTNESS,                                                             \
        .checksum = LIGHT_SOLID + (r) + (g) + (b) + FULL_BRIGHTNESS,                               \
    }

static const SolidLighting orange = SOLID_LIGHTING(255, 30, 0);
static const SolidLighting coral = SOLID_LIGHTING(255, 54, 60);

static const void *model_lighting(uint8_t model, uint16_t *size)
{
    if (model == ORANGE_MODEL) {
        if (size)
            *size = sizeof(orange);
        return &orange;
    }
    if (model == CORAL_MODEL) {
        if (size)
            *size = sizeof(coral);
        return &coral;
    }
    if (size)
        *size = 0;
    return NULL;
}

_Static_assert(sizeof(DefaultLighting) == 22, "wrapped lighting record");

const DefaultLighting common_lighting = DEFAULT_LIGHTING;

const void *default_lighting(uint8_t model, uint16_t *size)
{
    const void *preset = model_lighting(model, size);
    if (preset)
        return preset;
    if (size)
        *size = sizeof(common_lighting);
    return &common_lighting;
}
