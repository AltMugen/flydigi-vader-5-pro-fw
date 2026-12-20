#include "actions.h"
#include "state.h"

/* The old state's leave runs first, then the new state's prepare, start and
 * finish. */
typedef struct {
    int (*prepare)(const DeviceStatus *s);
    int (*start)(const DeviceStatus *s);
    void (*leave)(const DeviceStatus *s);
    void (*finish)(const DeviceStatus *s);
} Transition;

/* A step left out is one the state does not need: nothing is called, and a
 * missing check passes. */
static const Transition transitions[STATE_COUNT] = {
    [STATE_BOOT] = {.prepare = prepare_boot, .start = start_boot, .finish = finish_silent},
    [STATE_FACTORY] = {.start = start_factory, .finish = finish_silent},
    [STATE_SEQUENCE] = {.finish = finish_silent},
    [STATE_SLEEP] = {.finish = finish_silent},
    [STATE_READY] = {.finish = finish_silent},
    [STATE_RUN] = {.start = start_run, .leave = leave_run, .finish = finish_run},
    [STATE_RUN_WIRELESS] = {.start = start_run, .leave = leave_run, .finish = finish_run},
    [STATE_COMPANION] = {.start = start_io, .leave = leave_io, .finish = finish_run},
    [STATE_RAW] = {.start = start_io, .leave = leave_io, .finish = finish_run},
};

int transition(RunState from, RunState to)
{
    if (!to || to >= STATE_COUNT || from >= STATE_COUNT)
        return 0;
    if (from == to)
        return 1;

    const Transition *old = from != STATE_NONE ? &transitions[from] : 0;
    const DeviceStatus *s = device_status();
    if (old && old->leave)
        old->leave(s);
    const Transition *next = &transitions[to];
    if (next->prepare && !next->prepare(s))
        return 0;
    if (next->start && !next->start(s))
        return 0;
    if (next->finish)
        next->finish(s);
    return 1;
}
