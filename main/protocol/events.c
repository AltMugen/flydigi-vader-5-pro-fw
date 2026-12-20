/* Events for the host: a short queue that the scheduler empties a frame at a
 * time. */
#include "protocol/events.h"
#include "base/wire.h"
#include "protocol/diagnostic_commands.h"
#include <stddef.h>
#include <string.h>

enum { EVENT_COUNT = 16 };

/* An event is named by its group and code. The code gives the two argument
 * bytes their meaning, and a longer event carries data after them. The frame
 * carries all but the size, as they stand here. */
typedef struct {
    uint8_t group, code, args[2];
    uint8_t data[22], size;
} Event;

_Static_assert(offsetof(Event, data) == 4 && offsetof(Event, size) <= MAX_REQUEST,
               "an event is the payload of its frame");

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
    const Event *event = &queue.events[queue.read_index];
    queue.read_index = (queue.read_index + 1) % EVENT_COUNT;
    --queue.count;
    legacy_frame(frame, LEGACY_EVENT, event, offsetof(Event, data) + event->size);
    return REPORT_SIZE;
}
