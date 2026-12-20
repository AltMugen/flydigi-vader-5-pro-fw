#ifndef MAIN_MAPPING_PASS_H
#define MAIN_MAPPING_PASS_H

#include "mapping/engine_io.h"
#include "mapping/layer.h"
#include "mapping/runtime_state.h"

void sample_keys(MappingRuntime *rt, const MappingInput *input);
void process_actions(MappingRuntime *rt, const MappingConfig *config, MappingLayer *layer,
                     const MappingInput *input, FrameResult *out, uint16_t elapsed);

#endif
