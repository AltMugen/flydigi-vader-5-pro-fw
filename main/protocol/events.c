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

static Event events[EVENT_COUNT];
static uint8_t event_read_index, event_write_index, event_count;

void queue_event(uint8_t group, uint8_t code, uint8_t arg0, uint8_t arg1, const void *data,
                 uint8_t size)
{
    if (event_count >= EVENT_COUNT) {
        event_read_index = (event_read_index + 1) % EVENT_COUNT;
        --event_count;
    }
    ++event_count;
    Event *event = &events[event_write_index];
    event_write_index = (event_write_index + 1) % EVENT_COUNT;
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
    if (!frame || capacity < REPORT_SIZE || !event_count)
        return 0;
    Event *event = &events[event_read_index];
    event_read_index = (event_read_index + 1) % EVENT_COUNT;
    --event_count;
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
