#ifndef MAIN_MAPPING_ACTIVATORS_H
#define MAIN_MAPPING_ACTIVATORS_H

#include "mapping/layer.h"
#include "mapping/state.h"

/* One handler per activator kind. Each queues the actions its key state calls for. */
void handle_edge(const MappingConfig *config, MappingRuntime *rt, const Activator *key,
                 ButtonState *state, ActionQueue *queue, uint16_t elapsed);
void handle_gesture(const MappingConfig *config, MappingRuntime *rt, const Activator *key,
                    ButtonState *state, ActionQueue *queue, uint16_t elapsed);
void handle_toggle(const MappingConfig *config, MappingRuntime *rt, const Activator *key,
                   ButtonState *state, ActionQueue *queue, uint16_t elapsed);
void handle_hold(const MappingConfig *config, MappingRuntime *rt, const Activator *key,
                 ButtonState *state, ActionQueue *queue, uint16_t elapsed);
void execute_mappings(const MappingConfig *config, MappingRuntime *rt, const MappingInput *input,
                      ActionQueue *queue, uint16_t elapsed);

#endif
