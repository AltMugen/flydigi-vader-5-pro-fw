#ifndef MAIN_MAPPING_RUNTIME_H
#define MAIN_MAPPING_RUNTIME_H

#include "mapping/state.h"

extern MappingRuntime runtime;

_Bool button_down(const MappingInput *input, uint8_t key);
uint32_t button_mask(const MappingInput *input);
void runtime_init(MappingRuntime *rt);
void runtime_clear(MappingRuntime *rt);
void runtime_reset(MappingRuntime *rt);
void clear_result(MappingResult *result);

#endif
