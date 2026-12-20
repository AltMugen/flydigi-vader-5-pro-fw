#include "actions.h"
#include "state.h"

typedef struct {
    Check *prepare;
    Check *start;
    Notify *leave;
    Notify *finish;
} Transition;

static const Transition transitions[STATE_COUNT] = {
    {0},
    {prepare_boot, start_boot, leave_boot, finish_boot},
    {prepare_factory, start_factory, leave_factory, finish_factory},
    {prepare_sequence, start_sequence, leave_sequence, finish_sequence},
    {prepare_sleep, start_sleep, leave_sleep, finish_sleep},
    {prepare_ready, start_ready, leave_ready, finish_ready},
    {prepare_run, start_run, leave_run, finish_run},
    {prepare_run, start_run, leave_run, finish_run},
    {prepare_companion, start_io, leave_io, finish_run},
    {prepare_raw, start_io, leave_io, finish_run},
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
