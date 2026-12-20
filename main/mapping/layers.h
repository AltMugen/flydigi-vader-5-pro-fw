#ifndef MAIN_MAPPING_LAYERS_H
#define MAIN_MAPPING_LAYERS_H

#include "mapping/layer.h"
#include "mapping/runtime_state.h"
#include <stdbool.h>

void reset_actions(MappingRuntime *rt, const MappingConfig *config, FrameResult *out,
                   bool keep_down);
bool switch_layer(MappingRuntime *rt, const MappingConfig *config, MappingLayer *layer,
                  FrameResult *out);

#endif
