#ifndef MAIN_MAPPING_RUNTIME_H
#define MAIN_MAPPING_RUNTIME_H

#include "mapping/runtime_state.h"

extern MappingRuntime runtime;

bool button_down(MappingRuntime *rt, const MappingInput *input, uint8_t key);
uint32_t button_mask(MappingRuntime *rt, const MappingInput *input);
void runtime_init(MappingRuntime *rt);
void runtime_clear(MappingRuntime *rt);
void runtime_reset(MappingRuntime *rt);
void clear_outputs(HeldOutputs *outputs);

#endif
