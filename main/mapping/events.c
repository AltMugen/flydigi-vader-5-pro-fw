#include "runtime.h"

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

int add_event(ActionQueue *queue, uint8_t type, uint8_t code, uint8_t source)
{
    if (!queue || queue->count >= MAX_EVENTS)
        return 0;
    ActionEvent *event = &queue->items[queue->count];
    event->type = type;
    event->code = code;
    event->source = source;
    event->delay = 0;
    ++queue->count;
    return 1;
}

int append_event(ActionQueue *queue, const ActionEvent *event)
{
    if (!queue || !event || queue->count >= MAX_EVENTS)
        return 0;
    queue->items[queue->count] = *event;
    ++queue->count;
    return 1;
}

void clear_events(ActionQueue *queue)
{
    if (queue)
        queue->count = 0;
}

int schedule_action(ActionQueue *queue, uint8_t type, uint8_t code, uint8_t source, uint16_t delay)
{
    if (!queue || queue->count >= MAX_EVENTS)
        return 0;
    ActionEvent *event = &queue->items[queue->count];
    event->type = type;
    event->code = code;
    event->source = source;
    event->delay = delay;
    event->detail = 0;
    ++queue->count;
    return 1;
}

void clear_layer_events(ActionQueue *queue)
{
    if (!queue)
        return;
    uint8_t used = 0;
    for (uint8_t i = 0; i < queue->count; ++i) {
        if (queue->items[i].type == 20 || queue->items[i].type == 21)
            continue;
        if (used != i)
            queue->items[used] = queue->items[i];
        ++used;
    }
    queue->count = used;
}
