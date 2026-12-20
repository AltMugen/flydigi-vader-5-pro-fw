#ifndef MAIN_MAPPING_TURBO_H
#define MAIN_MAPPING_TURBO_H

#include "mapping/state.h"

void run_turbo(MappingRuntime *rt, uint32_t elapsed);
void clear_turbo(MappingRuntime *rt);
void add_turbo_owner(uint8_t key, uint16_t interval, MappingRuntime *rt, uint8_t source);
void remove_turbo_owner(uint8_t key, MappingRuntime *rt, uint8_t source);

#endif
