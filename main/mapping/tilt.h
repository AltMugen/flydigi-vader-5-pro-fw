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
} MotionMapping;

/* Written by the loader in tilt_load.c, read by tilt.c. */
extern MotionMapping motion_mapping;

int gyro_mapped(void);
void reset_gyro_mapping(void);
void mask_axes(MappingResult *out);
void map_gyro(const MappingInput *input, MappingResult *out, uint32_t elapsed);

#endif
