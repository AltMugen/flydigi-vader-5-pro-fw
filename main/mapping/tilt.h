#ifndef MAIN_MAPPING_TILT_H
#define MAIN_MAPPING_TILT_H

#include "mapping/curve.h"
#include "mapping/engine_io.h"
#include "mapping/layer.h"
#include "mapping/runtime_state.h"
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

/* Takes the mappings the loader read and starts them from rest. */
void tilt_configure(const TiltMapping *mapping);
bool tilt_mapped(void);
void tilt_reset(void);
void mask_axes(const MappingLayer *layer, FrameResult *out);
void tilt_apply(MappingRuntime *rt, const MappingInput *input, FrameResult *out, uint32_t elapsed);

#endif
