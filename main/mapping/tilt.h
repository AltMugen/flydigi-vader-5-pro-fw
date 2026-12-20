#ifndef MAIN_MAPPING_TILT_H
#define MAIN_MAPPING_TILT_H

#include "mapping/curve.h"
#include "mapping/io.h"
#include <stdbool.h>

typedef struct {
    bool tilt_enabled;
    uint8_t axis_x, axis_y, stick, invert;
    bool mouse_enabled;
    uint8_t mouse_stick;
    bool exclusive, gated;
    uint8_t key_count;
    bool toggle[2];
    uint8_t key[2];
    uint8_t suppressed[4];
    Curve tilt, mouse;
} TiltMapping;

/* Written by the loader in tilt_load.c, read by tilt.c. */
extern TiltMapping tilt_mapping;

bool tilt_mapped(void);
void tilt_reset(void);
void mask_axes(MappingResult *out);
void tilt_apply(const MappingInput *input, MappingResult *out, uint32_t elapsed);

#endif
