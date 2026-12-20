#ifndef MAIN_MAPPING_TILT_H
#define MAIN_MAPPING_TILT_H

#include "mapping/curve.h"
#include "mapping/io.h"

typedef struct {
    uint8_t tilt_enabled;
    uint8_t axis_x, axis_y, stick, invert;
    uint8_t mouse_enabled, mouse_stick, exclusive;
    uint8_t gated, key_count, toggle[2], key[2];
    uint8_t suppressed[4];
    Curve tilt, mouse;
} TiltMapping;

/* Written by the loader in tilt_load.c, read by tilt.c. */
extern TiltMapping tilt_mapping;

int tilt_mapped(void);
void tilt_reset(void);
void mask_axes(MappingResult *out);
void tilt_apply(const MappingInput *input, MappingResult *out, uint32_t elapsed);

#endif
