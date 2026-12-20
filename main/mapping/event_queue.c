#include "mapping/event_queue.h"
#include "mapping/activation.h"
#include "mapping/held_actions.h"
#include "mapping/macros.h"

enum { MAX_EVENTS = 32 };

void compact_events(ActionQueue *queue)
{
    uint8_t used = 0;
    for (uint8_t i = 0; i < queue->count; ++i) {
        if (queue->items[i].delay == UINT16_MAX)
            continue;
        if (i != used)
            queue->items[used] = queue->items[i];
        ++used;
    }
    if (used != queue->count)
        queue->count = used;
}

void events_init(ActionQueue *queue)
{
    if (queue)
        memset(queue, 0, sizeof *queue);
}

bool add_event(ActionQueue *queue, uint8_t type, uint8_t code, uint8_t source)
{
    if (!queue || queue->count >= MAX_EVENTS)
        return false;
    ActionEvent *event = &queue->items[queue->count];
    event->type = type;
    event->code = code;
    event->source = source;
    event->delay = 0;
    ++queue->count;
    return true;
}

bool append_event(ActionQueue *queue, const ActionEvent *event)
{
    if (!queue || !event || queue->count >= MAX_EVENTS)
        return false;
    queue->items[queue->count] = *event;
    ++queue->count;
    return true;
}

void clear_events(ActionQueue *queue)
{
    if (queue)
        queue->count = 0;
}

bool schedule_action(ActionQueue *queue, uint8_t type, uint8_t code, uint8_t source, uint16_t delay)
{
    if (!queue || queue->count >= MAX_EVENTS)
        return false;
    ActionEvent *event = &queue->items[queue->count];
    event->type = type;
    event->code = code;
    event->source = source;
    event->delay = delay;
    event->action = 0;
    event->value = 0;
    ++queue->count;
    return true;
}

void clear_layer_events(ActionQueue *queue)
{
    if (!queue)
        return;
    uint8_t used = 0;
    for (uint8_t i = 0; i < queue->count; ++i) {
        if (queue->items[i].type == EVENT_SHIFT || queue->items[i].type == EVENT_LAYER)
            continue;
        if (used != i)
            queue->items[used] = queue->items[i];
        ++used;
    }
    queue->count = used;
}

void run_events(MappingRuntime *rt, const MappingConfig *config, const MappingLayer *layer,
                FrameResult *out, uint32_t elapsed)
{
    if (!rt)
        return;
    ActionQueue *queue = &rt->events;
    for (uint8_t i = 0; i < queue->count; ++i) {
        ActionEvent *event = &queue->items[i];
        if (event->delay == UINT16_MAX)
            continue;
        if (event->delay) {
            if (event->delay > elapsed) {
                event->delay -= elapsed;
                continue;
            }
            event->delay = 0;
        }
        switch (event->type) {
            case EVENT_PRESS:
                if (event->code < KEY_COUNT)
                    hold_button(rt, event->code);
                break;
            case EVENT_RELEASE:
                if (event->code < KEY_COUNT)
                    release_button(rt, event->code);
                break;
            case EVENT_END_ACTION: {
                Action action = {0};
                action.type = event->action;
                switch (action.type) {
                    case ACTION_KEY:
                        action.code = event->code;
                        action.value = event->value;
                        break;
                    case ACTION_MOUSE:
                    case ACTION_MEDIA:
                        action.code = event->code;
                        break;
                    default:
                        break;
                }
                release_macro_action(rt, &action);
                break;
            }
            case EVENT_START_MACRO:
                start_macro(rt, config, layer, event->code, event->source);
                break;
            case EVENT_STOP_MACRO:
                remove_macro_owner(rt, config, layer, event->code, event->source);
                break;
            case EVENT_SHIFT:
            case EVENT_LAYER:
                continue;
            default:
                break;
        }
        event->delay = UINT16_MAX;
    }
    compact_events(queue);
}
