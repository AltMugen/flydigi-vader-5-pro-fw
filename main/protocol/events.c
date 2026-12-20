/* Events for the host: a short queue that the scheduler empties a frame at a
 * time. */
#include "protocol/events.h"
#include "protocol/command.h"
#include "protocol/diagnostic_commands.h"
#include <string.h>

enum { EVENT_COUNT = 16 };

/* An event is named by its group and code. The code gives the two argument
 * bytes their meaning, and a longer event carries data after them. */
typedef struct {
    uint8_t group, code, args[2];
    uint8_t data[22], size;
} Event;

/* The queue: count events, the oldest at read_index. */
static struct {
    Event events[EVENT_COUNT];
    uint8_t read_index, write_index, count;
} queue;

void queue_event(uint8_t group, uint8_t code, uint8_t arg0, uint8_t arg1, const void *data,
                 uint8_t size)
{
    if (queue.count >= EVENT_COUNT) {
        queue.read_index = (queue.read_index + 1) % EVENT_COUNT;
        --queue.count;
    }
    ++queue.count;
    Event *event = &queue.events[queue.write_index];
    queue.write_index = (queue.write_index + 1) % EVENT_COUNT;
    event->group = group;
    event->code = code;
    event->args[0] = arg0;
    event->args[1] = arg1;
    if (data && size) {
        if (size > sizeof event->data)
            size = sizeof event->data;
        memcpy(event->data, data, size);
        event->size = size;
    } else {
        event->size = 0;
    }
}

uint8_t event_poll(uint8_t *frame, uint8_t capacity)
{
    if (!frame || capacity < REPORT_SIZE || !queue.count)
        return 0;
    Event *event = &queue.events[queue.read_index];
    queue.read_index = (queue.read_index + 1) % EVENT_COUNT;
    --queue.count;
    uint8_t payload[MAX_REQUEST];
    payload[0] = event->group;
    payload[1] = event->code;
    payload[2] = event->args[0];
    payload[3] = event->args[1];
    uint8_t size = event->size;
    if (size) {
        if (size > sizeof payload - 4)
            size = sizeof payload - 4;
        memcpy(payload + 4, event->data, size);
    }
    legacy_frame(frame, LEGACY_EVENT, payload, size + 4);
    return REPORT_SIZE;
}
