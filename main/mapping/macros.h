#ifndef MAIN_MAPPING_MACROS_H
#define MAIN_MAPPING_MACROS_H

#include "mapping/state.h"

void reset_macros(const MappingConfig *config, MappingRuntime *rt);
void start_macro(const MappingConfig *config, MappingRuntime *rt, uint8_t id, uint8_t source);
void stop_macro(const MappingConfig *config, MappingRuntime *rt, uint8_t id);
void run_macros(const MappingConfig *config, MappingRuntime *rt, MappingResult *out,
                uint32_t elapsed);
void remove_macro_owner(const MappingConfig *config, MappingRuntime *rt, uint8_t id,
                        uint8_t source);

#endif
