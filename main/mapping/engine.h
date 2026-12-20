#ifndef MAIN_MAPPING_ENGINE_H
#define MAIN_MAPPING_ENGINE_H

#include "mapping/io.h"
#include <stdint.h>

typedef struct {
    uint8_t major, minor;
    const char *build;
    const char *name;
    uint16_t max_layers;
    uint16_t slots;
} MappingVersion;

const MappingVersion *engine_version(void);
int engine_init(void);
void engine_reset(void);
int engine_step(const MappingInput *input, FrameResult *out, uint16_t elapsed);
int engine_load(const uint8_t *data, uint32_t size);

#endif
