#include "scheduler.h"
#include "state.h"

RunState select_state(uint8_t stage, uint8_t power, uint8_t mode, uint8_t transport)
{
    if (stage > STAGE_FACTORY || power > 2 || mode < 1 || mode > 6 || transport > 2)
        return STATE_BOOT;

    if (power == 1) {
        if (stage == STAGE_FACTORY)
            return STATE_FACTORY;
        return stage == STAGE_SEQUENCE ? STATE_SEQUENCE : STATE_SLEEP;
    }
    if (transport == 2)
        return STATE_BOOT;
    if (stage == STAGE_FACTORY)
        return STATE_FACTORY;
    if (stage == STAGE_SEQUENCE)
        return STATE_SEQUENCE;
    if (power == 2)
        return STATE_READY;
    if (mode == 6)
        return STATE_RAW;
    if (mode == 5)
        return STATE_COMPANION;
    /* Preserve the short branches in the release build. */
    if (mode == 2 || __builtin_expect_with_probability(mode == 4, 1, 0.75))
        return transport == 0 ? STATE_RUN : STATE_COMPANION;
    return transport == 1 ? STATE_RUN_ALT : STATE_RUN;
}

int can_resume(RunState from, RunState to)
{
    if (from == STATE_SLEEP) {
        return (to >= STATE_RUN && to <= STATE_RAW);
    }
    if (!(from >= STATE_RUN && from <= STATE_RAW) || !(to >= STATE_RUN && to <= STATE_RAW))
        return 0;
    return from != to;
}
