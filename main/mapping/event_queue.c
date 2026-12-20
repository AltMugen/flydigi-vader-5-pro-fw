#include "mapping/event_queue.h"
#include "mapping/activation.h"
#include "mapping/held_actions.h"
#include "mapping/macros.h"

enum { MAX_EVENTS = 32 };

/* ActionEvent.delay of an event that has been carried out. compact_events()
 * drops it. */
enum { EVENT_DONE = UINT16_MAX };

void compact_events(ActionQueue *queue)
{
    uint8_t used = 0;
    for (uint8_t i = 0; i < queue->count; ++i) {
        if (queue->items[i].delay == EVENT_DONE)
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

/* Count down the delay of an event. True once it has run out. */
static bool event_due(ActionEvent *event, uint32_t elapsed)
{
    if (event->delay > elapsed) {
        event->delay -= elapsed;
        return false;
    }
    event->delay = 0;
    return true;
}

/* Release an action that was pressed for a moment. A key, a mouse button and
 * a media key are released by their code, the others by their type alone. */
static void end_action(MappingRuntime *rt, const ActionEvent *event)
{
    Action action = {.type = event->action};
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
}

/* Carry out what is due. The events that ask for another layer stay in the
 * queue for switch_layer(). */
void run_events(MappingRuntime *rt, const MappingConfig *config, const MappingLayer *layer,
                FrameResult *out, uint32_t elapsed)
{
    if (!rt)
        return;
    ActionQueue *queue = &rt->events;
    for (uint8_t i = 0; i < queue->count; ++i) {
        ActionEvent *event = &queue->items[i];
        if (event->delay == EVENT_DONE || !event_due(event, elapsed))
            continue;
        switch (event->type) {
            case EVENT_PRESS:
                if (event->code < KEY_COUNT)
                    hold_button(rt, event->code);
                break;
            case EVENT_RELEASE:
                if (event->code < KEY_COUNT)
                    release_button(rt, event->code);
                break;
            case EVENT_END_ACTION:
                end_action(rt, event);
                break;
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
        event->delay = EVENT_DONE;
    }
    compact_events(queue);
}
