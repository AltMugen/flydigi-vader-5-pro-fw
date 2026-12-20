#ifndef MAIN_MAPPING_LAYERS_H
#define MAIN_MAPPING_LAYERS_H

#include "mapping/layer.h"
#include "mapping/state.h"

const MappingLayer *active_layer(const MappingConfig *config, const MappingRuntime *rt);
void reset_actions(const MappingConfig *config, MappingRuntime *rt, MappingResult *out,
                   ActionQueue *queue, uint8_t keep_down);
int switch_layer(const MappingConfig *config, MappingRuntime *rt, ActionQueue *queue,
                 const MappingInput *input, MappingResult *out);

#endif
