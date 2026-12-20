#ifndef MAIN_MAPPING_BUTTONS_H
#define MAIN_MAPPING_BUTTONS_H

#include "mapping/state.h"

enum { EDGE_IDLE, EDGE_PRESS, EDGE_DOWN, EDGE_RELEASE };
enum {
    GESTURE_IDLE,
    FIRST_PRESS,
    FIRST_DOWN,
    LONG_PRESS,
    LONG_DOWN,
    WAIT_SECOND,
    SINGLE_TAP,
    DOUBLE_PRESS,
    DOUBLE_DOWN,
    LONG_RELEASE,
    DOUBLE_RELEASE
};

static inline void update_pending(MappingRuntime *rt, uint8_t source, const ButtonState *state)
{
    if (!state->down && !(state->gesture || state->edge || state->latched))
        rt->pending &= ~(1u << source);
    else
        rt->pending |= (1u << source);
}

void reset_button(ButtonState *button);
uint8_t button_edge(const ButtonState *button, uint8_t edge);
void reset_buttons(const MappingConfig *config, MappingRuntime *rt);
int update_edge(ButtonState *button, uint32_t time);
int update_gesture(const MappingConfig *config, ButtonState *button, uint8_t key, uint32_t time);
int update_buttons(const MappingConfig *config, MappingRuntime *rt, uint32_t time);

#endif
