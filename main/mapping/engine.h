#ifndef MAIN_MAPPING_ENGINE_H
#define MAIN_MAPPING_ENGINE_H

#include "input/inputs.h"

typedef struct {
    uint8_t major, minor;
    const char *build;
    const char *name;
    uint16_t max_layers;
    uint16_t slots;
} MappingVersion;

typedef struct {
    uint16_t buttons;
    int16_t sticks[4];
    uint16_t lt, rt;
    uint8_t left, right, status[2], valid;
} MappingOutput;

typedef struct {
    uint32_t buttons;
    uint8_t buttons_valid;
    int16_t sticks[4];
    uint16_t lt, rt;
    uint8_t axes_valid;
    int16_t gyro[3], accel[3];
    uint8_t imu_valid;
    uint8_t left, right, local_left, local_right;
    MappingOutput output;
    KeyboardMouse keyboard;
} MappingFrame;

_Static_assert(sizeof(MappingFrame) == 72, "mapping engine frame");

const MappingVersion *engine_version(void);
int engine_init(void);
int engine_load(const uint8_t *data, uint32_t size);
int engine_process(MappingFrame *frame, uint16_t elapsed);

#endif
