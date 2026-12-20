#ifndef MAIN_MAPPING_ENGINE_H
#define MAIN_MAPPING_ENGINE_H

#include "mapping/engine_io.h"
#include <stdint.h>

typedef struct {
    uint8_t major, minor;
    const char *build;
    const char *name;
    uint16_t max_layers;
    uint16_t slots;
} MappingVersion;

/* Why the engine did not do what it was asked. The numbers are the factory
 * image's, which is why one is missing. */
typedef enum {
    MAPPING_OK = 0,
    MAPPING_NOT_READY = 1, /* engine_init() has not run */
    MAPPING_NO_DATA = 2,   /* a pointer is null */
    MAPPING_NO_TIME = 3,   /* no time has passed since the last sample */
    MAPPING_REFUSED = 5,   /* the loader found a fault in the payload */
    MAPPING_EMPTY = 6      /* the payload has no bytes */
} MappingStatus;

const MappingVersion *engine_version(void);
void engine_init(void);
void engine_reset(void);
MappingStatus engine_step(const MappingInput *input, FrameResult *out, uint16_t elapsed);
MappingStatus engine_load(const uint8_t *data, uint32_t size);

#endif
