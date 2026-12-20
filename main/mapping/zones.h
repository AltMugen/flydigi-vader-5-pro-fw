#ifndef MAIN_MAPPING_ZONES_H
#define MAIN_MAPPING_ZONES_H

#include "mapping/layer.h"
#include "mapping/state.h"

typedef struct {
    int16_t start, end;
    uint8_t wraps;
} AngleRange;

extern const AngleRange direction_ranges[3][8];

void init_zones(ZoneState *zones);
void reset_zones(ZoneState *zones);
void update_zones(const MappingConfig *config, MappingRuntime *rt, const MappingInput *input,
                  MappingResult *out, uint32_t elapsed);

#endif
