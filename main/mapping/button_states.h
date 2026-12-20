#ifndef MAIN_MAPPING_BUTTON_STATES_H
#define MAIN_MAPPING_BUTTON_STATES_H

#include "mapping/layer.h"
#include "mapping/runtime_state.h"
#include <stdbool.h>

static inline void update_pending(MappingRuntime *rt, uint8_t source, const ButtonState *state)
{
    if (!state->down && !(state->gesture || state->edge || state->latched))
        rt->pending &= ~(1u << source);
    else
        rt->pending |= (1u << source);
}

void reset_button(ButtonState *button);
bool button_edge(const ButtonState *button, Edge edge);
void reset_buttons(MappingRuntime *rt, const MappingConfig *config);
bool update_edge(ButtonState *button, uint32_t time);
bool update_buttons(MappingRuntime *rt, const MappingConfig *config, const MappingLayer *layer,
                    uint32_t time);

#endif
