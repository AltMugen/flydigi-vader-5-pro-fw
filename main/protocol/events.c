#include "events.h"
#include "legacy.h"
#include "command.h"
#include "diagnostics.h"
#include "driver/delay.h"
#include <string.h>

enum { EVENT_COUNT = 16 };

typedef struct {
    uint8_t group, code, first, second;
    uint8_t data[22], size;
} Event;

static Event events[EVENT_COUNT];
static uint8_t read_index, write_index, count;
TestStream test_stream;

uint8_t stream_poll(uint8_t *frame, uint8_t capacity)
{
    TestStream *s = &test_stream;
    if (!frame || capacity < REPORT_SIZE || !s->active)
        return 0;
    uint32_t now = ticks();
    if (s->deadline && (int32_t)(now - s->deadline) >= 0) {
        s->active = 0;
        return 0;
    }
    if (s->last_sent && now - s->last_sent < s->period)
        return 0;

    s->last_sent = now;
    uint8_t data[MAX_REQUEST];
    memset(data, 0, sizeof data);
    data[0] = STREAM_DATA;
    data[1] = s->sequence;
    data[2] = s->sequence >> 8;
    data[3] = now;
    data[4] = now >> 8;
    data[5] = now >> 16;
    data[6] = now >> 24;
    data[7] = s->rate;
    data[8] = s->rate >> 8;
    data[9] = s->last_received;
    data[10] = s->last_received >> 8;
    data[11] = s->received;
    data[12] = s->received >> 8;
    uint8_t length = s->length;
    if (length < STREAM_HEADER)
        length = STREAM_HEADER;
    if (length > sizeof data)
        length = sizeof data;
    for (uint8_t i = STREAM_HEADER; i < length; ++i)
        data[i] = s->sequence + i;
    ++s->sequence;
    ++s->sent;
    legacy_frame(frame, STREAM_COMMAND, data, length);
    return REPORT_SIZE;
}

uint8_t stream_active(void)
{
    return test_stream.active;
}

void queue_event(uint8_t group, uint8_t code, uint8_t first, uint8_t second,
                 const void *data, uint8_t size)
{
    if (count >= EVENT_COUNT) {
        read_index = (read_index + 1) % EVENT_COUNT;
        --count;
    }
    ++count;
    Event *event = &events[write_index];
    write_index = (write_index + 1) % EVENT_COUNT;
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
    if (!frame || capacity < REPORT_SIZE || !count)
        return 0;
    Event *event = &events[read_index];
    read_index = (read_index + 1) % EVENT_COUNT;
    --count;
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
    legacy_frame(frame, 0x36, payload, size + 4);
    return REPORT_SIZE;
}

uint8_t report_changes(uint8_t *frame, uint8_t capacity)
{
    return poll_snapshots(frame, capacity);
}
