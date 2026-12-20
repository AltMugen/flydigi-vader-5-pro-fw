#ifndef MAIN_MAPPING_TURBO_H
#define MAIN_MAPPING_TURBO_H

#include "mapping/runtime_state.h"

void run_turbo(MappingRuntime *rt, uint32_t elapsed);
void clear_turbo(MappingRuntime *rt);
void add_turbo_owner(MappingRuntime *rt, const MappingConfig *config, uint8_t key,
                     uint16_t interval, uint8_t source);
void remove_turbo_owner(MappingRuntime *rt, const MappingConfig *config, uint8_t key,
                        uint8_t source);

#endif
