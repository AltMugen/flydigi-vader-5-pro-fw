#include "input/mode_switch.h"

/* Only debounce_switch() changes these. candidate is the position of the
 * last reading and repeats how many readings in a row have shown it; mode is
 * the settled position, UINT8_MAX until the first one; changes counts the
 * moves of mode and wraps. */
static struct {
    SwitchPosition candidate;
    uint8_t repeats, mode, changes;
} switch_state;

void switch_debounce_init(void)
{
    switch_state.candidate = SWITCH_UNREAD;
    switch_state.repeats = 0;
    switch_state.mode = UINT8_MAX;
    switch_state.changes = 0;
}

static bool debounce_mode(void)
{
    if (switch_state.repeats < 8)
        return ++switch_state.repeats == 8;
    return true;
}

bool debounce_switch(SwitchPosition position)
{
    if (position == SWITCH_UNREAD)
        return false;
    if (switch_state.candidate != position) {
        switch_state.candidate = position;
        switch_state.repeats = 1;
    } else if (!debounce_mode()) {
        return false;
    }
    if (switch_state.repeats < 8 || switch_state.mode == position)
        return false;

    /* The first stable reading sets the position without announcing a change. */
    uint8_t previous = switch_state.mode;
    switch_state.mode = position;
    if (previous == UINT8_MAX)
        return false;
    ++switch_state.changes;
    return true;
}

uint8_t stable_mode(void)
{
    return switch_state.mode;
}

uint8_t mode_changes(void)
{
    return switch_state.changes;
}
