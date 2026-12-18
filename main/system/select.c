#include "state.h"

RunState select_state(uint8_t stage, uint8_t power, uint8_t mode, uint8_t transport)
{
    if (stage > 2 || power > 2 || mode < 1 || mode > 6 || transport > 2)
        return STATE_BOOT;

    if (power == 1) {
        if (stage == 2)
            return STATE_IDLE;
        return stage == 1 ? STATE_PAIR : STATE_SLEEP;
    }
    if (transport == 2)
        return STATE_BOOT;
    if (stage == 2)
        return STATE_IDLE;
    if (stage == 1)
        return STATE_PAIR;
    if (power == 2)
        return STATE_READY;
    if (mode == 6)
        return STATE_RADIO;
    if (mode == 5)
        return STATE_USB;
    /* Preserve the short branches in the release build. */
    if (mode == 2 || __builtin_expect_with_probability(mode == 4, 1, 0.75))
        return transport == 0 ? STATE_RUN : STATE_USB;
    return transport == 1 ? STATE_RUN_ALT : STATE_RUN;
}

int can_resume(RunState from, RunState to)
{
    if (from == STATE_SLEEP) {
        return (to >= STATE_RUN && to <= STATE_RADIO);
    }
    if (!(from >= STATE_RUN && from <= STATE_RADIO) || !(to >= STATE_RUN && to <= STATE_RADIO))
        return 0;
    return from != to;
}
