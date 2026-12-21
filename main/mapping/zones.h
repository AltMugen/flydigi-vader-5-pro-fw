#ifndef MAIN_MAPPING_ZONES_H
#define MAIN_MAPPING_ZONES_H

#include "mapping/layer.h"
#include "mapping/runtime_state.h"

void init_zones(ZoneState *zones);
void reset_zones(ZoneState *zones);
void update_zones(MappingRuntime *rt, const MappingConfig *config, const MappingLayer *layer,
                  const MappingInput *input, FrameResult *out, uint32_t elapsed);

#endif
