#ifndef MAIN_MAPPING_BUTTONS_H
#define MAIN_MAPPING_BUTTONS_H

#include "mapping/state.h"

/* ButtonState.edge. PRESS and RELEASE each last one sample, so a binding sees
 * every change exactly once. */
typedef enum { EDGE_IDLE, EDGE_PRESS, EDGE_DOWN, EDGE_RELEASE } Edge;

/* ButtonState.gesture: where a key is between a tap, a long press and a double
 * press. The states that a binding acts on (LONG_PRESS, SINGLE_TAP,
 * DOUBLE_PRESS and the two releases) each last one sample. */
typedef enum {
    GESTURE_IDLE,
    FIRST_PRESS,
    FIRST_DOWN,
    LONG_PRESS,
    LONG_DOWN,
    WAIT_SECOND, /* released once, the double-press window is still open */
    SINGLE_TAP,
    DOUBLE_PRESS,
    DOUBLE_DOWN,
    LONG_RELEASE,
    DOUBLE_RELEASE
} Gesture;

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
