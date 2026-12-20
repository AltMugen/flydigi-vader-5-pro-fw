#ifndef MAIN_MAPPING_MACROS_H
#define MAIN_MAPPING_MACROS_H

#include "mapping/layer.h"
#include "mapping/runtime_state.h"

void reset_macros(MappingRuntime *rt, const MappingConfig *config);
void start_macro(MappingRuntime *rt, const MappingConfig *config, const MappingLayer *layer,
                 uint8_t id, uint8_t source);
void stop_macro(MappingRuntime *rt, const MappingConfig *config, const MappingLayer *layer,
                uint8_t id);
void run_macros(MappingRuntime *rt, const MappingConfig *config, const MappingLayer *layer,
                FrameResult *out, uint32_t elapsed);
void remove_macro_owner(MappingRuntime *rt, const MappingConfig *config, const MappingLayer *layer,
                        uint8_t id, uint8_t source);

#endif
