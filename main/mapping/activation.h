#ifndef MAIN_MAPPING_ACTIVATION_H
#define MAIN_MAPPING_ACTIVATION_H

#include "mapping/action.h"
#include "mapping/state.h"

int press_macro_action(MappingRuntime *rt, const Action *action);
int release_macro_action(MappingRuntime *rt, const Action *action);
void activate_action(const MappingConfig *config, MappingRuntime *rt, const Action *action,
                     ActionQueue *queue, uint8_t source, _Bool pulse, uint16_t elapsed);
void deactivate_action(const MappingConfig *config, MappingRuntime *rt, const Action *action,
                       ActionQueue *queue, uint8_t source);

#endif
