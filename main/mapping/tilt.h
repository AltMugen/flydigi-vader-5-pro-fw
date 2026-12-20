#ifndef MAIN_MAPPING_TILT_H
#define MAIN_MAPPING_TILT_H

#include "mapping/curve.h"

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

#endif
