#include "mapping/activation.h"
#include "mapping/event_queue.h"
#include "mapping/held_actions.h"
#include "mapping/turbo.h"

enum { PULSE_MS = 20 };

bool press_macro_action(MappingRuntime *rt, const Action *action)
{
    if (!rt || !action)
        return false;
    return press_action(rt, action);
}

bool release_macro_action(MappingRuntime *rt, const Action *action)
{
    if (!rt || !action)
        return false;
    return release_action(rt, action);
}

static void init_release(ActionEvent *event, uint8_t source, uint8_t type, uint8_t code)
{
    memset(event, 0, sizeof *event);
    event->type = EVENT_END_ACTION;
    event->action = type;
    event->code = code;
    event->delay = PULSE_MS;
    event->source = source;
}

static void schedule_release(ActionQueue *queue, const Action *action, uint8_t source)
{
    if (action->type != ACTION_BUTTON) {
        ActionEvent event;
        switch (action->type) {
            case ACTION_KEY:
                init_release(&event, source, action->type, action->keycode);
                event.value = action->modifiers;
                break;
            case ACTION_MOUSE:
            case ACTION_MEDIA:
            /* Control targets share the event code byte with mouse and media keys. */
            case ACTION_TURBO:
            case ACTION_SHIFT:
            case ACTION_LAYER:
            case ACTION_MACRO:
                init_release(&event, source, action->type, action->target);
                break;
            default:
                init_release(&event, source, action->type, 0);
                break;
        }
        append_event(queue, &event);
        return;
    }
    if (action->code < KEY_COUNT)
        schedule_action(queue, EVENT_RELEASE, action->code, source, PULSE_MS);
}

void activate_action(MappingRuntime *rt, const MappingConfig *config, const Action *action,
                     uint8_t source, bool pulse, uint16_t elapsed)
{
    if (!config || !rt || !action)
        return;
    ActionQueue *queue = &rt->events;
    if (press_action(rt, action)) {
        if (pulse)
            schedule_release(queue, action, source);
        return;
    }
    switch (action->type) {
        case ACTION_TURBO: {
            uint16_t interval = action->value | (action->extra << 8);
            add_turbo_owner(rt, config, action->code, interval ? interval : 1, source);
            break;
        }
        case ACTION_SHIFT:
            add_event(queue, EVENT_SHIFT, action->target, source);
            break;
        case ACTION_LAYER:
            add_event(queue, EVENT_LAYER, action->target, source);
            break;
        case ACTION_MACRO:
            add_event(queue, EVENT_START_MACRO, action->target, source);
            if (pulse)
                schedule_action(queue, EVENT_STOP_MACRO, action->target, source, PULSE_MS);
            break;
        default:
            break;
    }
}

void deactivate_action(MappingRuntime *rt, const MappingConfig *config, const Action *action,
                       uint8_t source)
{
    if (!config || !rt || !action)
        return;
    if (release_action(rt, action))
        return;
    switch (action->type) {
        case ACTION_TURBO:
            remove_turbo_owner(rt, config, action->code, source);
            break;
        case ACTION_MACRO:
            add_event(&rt->events, EVENT_STOP_MACRO, action->target, source);
            break;
        default:
            break;
    }
}
