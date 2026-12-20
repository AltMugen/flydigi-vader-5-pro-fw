#ifndef MAIN_MAPPING_ACTIVATORS_H
#define MAIN_MAPPING_ACTIVATORS_H

#include "mapping/layer.h"
#include "mapping/runtime_state.h"

/* One handler per activator kind. Each queues the actions its key state calls for. */
void handle_edge(MappingRuntime *rt, const MappingConfig *config, const Activator *key,
                 ButtonState *state, uint16_t elapsed);
void handle_gesture(MappingRuntime *rt, const MappingConfig *config, const Activator *key,
                    ButtonState *state, uint16_t elapsed);
void handle_toggle(MappingRuntime *rt, const MappingConfig *config, const Activator *key,
                   ButtonState *state, uint16_t elapsed);
void handle_hold(MappingRuntime *rt, const MappingConfig *config, const Activator *key,
                 ButtonState *state, uint16_t elapsed);
void execute_mappings(MappingRuntime *rt, const MappingConfig *config, const MappingLayer *layer,
                      const MappingInput *input, uint16_t elapsed);

#endif
