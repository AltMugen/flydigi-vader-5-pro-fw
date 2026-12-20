/* Events for the host: a short queue that the scheduler empties a frame at a
 * time. */
#include "protocol/events.h"
#include "protocol/command.h"
#include "protocol/diagnostics.h"
#include "protocol/legacy.h"
#include <string.h>

enum { EVENT_REPLY = 0x36 };

enum { EVENT_COUNT = 16 };

typedef struct {
    uint8_t group, code, first, second;
    uint8_t data[22], size;
} Event;

static Event events[EVENT_COUNT];
static uint8_t event_read_index, event_write_index, event_count;

void queue_event(uint8_t group, uint8_t code, uint8_t first, uint8_t second, const void *data,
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
    event->first = first;
    event->second = second;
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
    payload[2] = event->first;
    payload[3] = event->second;
    uint8_t size = event->size;
    if (size) {
        if (size > sizeof payload - 4)
            size = sizeof payload - 4;
        memcpy(payload + 4, event->data, size);
    }
    legacy_frame(frame, EVENT_REPLY, payload, size + 4);
    return REPORT_SIZE;
}

uint8_t report_changes(uint8_t *frame, uint8_t capacity)
{
    return poll_snapshots(frame, capacity);
}
