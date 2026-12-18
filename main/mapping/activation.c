#include "runtime.h"

int press_macro_action(MappingRuntime *rt, const Action *action)
{
    if (!rt || !action)
        return 0;
    return press_action(rt, action);
}

int release_macro_action(MappingRuntime *rt, const Action *action)
{
    if (!rt || !action)
        return 0;
    return release_action(rt, action);
}

void deactivate_action(const MappingConfig *config, MappingRuntime *rt, const Action *action,
                       ActionQueue *queue, uint8_t source)
{
    if (!config || !rt || !action)
        return;
    if (release_action(rt, action))
        return;
    switch (action->type) {
    case ACTION_TURBO:
        remove_turbo_owner(action->code, rt, source);
        break;
    case ACTION_MACRO:
        if (queue)
            add_event(queue, EVENT_STOP_MACRO, action->code, source);
        break;
    }
}
