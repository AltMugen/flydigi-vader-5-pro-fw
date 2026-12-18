#ifndef MAIN_MAPPING_MOTION_H
#define MAIN_MAPPING_MOTION_H

#include "layer.h"
#include "curve.h"

typedef struct {
    uint8_t tilt_enabled;
    uint8_t axis_x, axis_y, stick, invert;
    uint8_t mouse_enabled, mouse_stick, exclusive;
    uint8_t gated, key_count, toggle[2], key[2];
    uint8_t suppressed[4];
    Curve tilt, mouse;
} MotionMapping;

_Static_assert(sizeof(MotionMapping) == 84, "motion bindings");

extern MotionMapping motion_mapping;
int setup_gyro_curve(const uint8_t *data, Curve *curve);
int32_t scale_gyro(const MappingInput *input, uint8_t axis, uint8_t invert);
void mask_axes(MappingResult *out);

#endif
