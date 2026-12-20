#ifndef MAIN_MAPPING_ACTIVATION_H
#define MAIN_MAPPING_ACTIVATION_H

#include "mapping/action.h"
#include "mapping/runtime_state.h"
#include <stdbool.h>

bool press_macro_action(MappingRuntime *rt, const Action *action);
bool release_macro_action(MappingRuntime *rt, const Action *action);
void activate_action(MappingRuntime *rt, const MappingConfig *config, const Action *action,
                     uint8_t source, bool pulse, uint16_t elapsed);
void deactivate_action(MappingRuntime *rt, const MappingConfig *config, const Action *action,
                       uint8_t source);

#endif
