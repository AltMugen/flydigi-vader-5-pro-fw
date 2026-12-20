#ifndef MAIN_MAPPING_HELD_ACTIONS_H
#define MAIN_MAPPING_HELD_ACTIONS_H

#include "mapping/action.h"
#include "mapping/runtime_state.h"
#include <stdbool.h>

bool press_action(MappingRuntime *rt, const Action *action);
bool release_action(MappingRuntime *rt, const Action *action);
int8_t mouse_delta(int16_t *sum, int8_t delta);
void hold_button(MappingRuntime *rt, uint8_t button);
void release_button(MappingRuntime *rt, uint8_t button);
void clear_buttons(MappingRuntime *rt);

#endif
