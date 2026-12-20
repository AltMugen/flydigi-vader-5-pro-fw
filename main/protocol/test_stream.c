/* The test stream: numbered frames sent at a set rate, so that the host can
 * count what the link loses in each direction. */
#include "protocol/events.h"
#include "protocol/command.h"
#include "protocol/legacy.h"
#include "driver/delay.h"
#include <string.h>

enum { STREAM_COMMAND = 0x3c };
enum { STREAM_DATA = 0x80, STREAM_HEADER = 13 };
enum { BAD_LENGTH = 0xfd, UNSUPPORTED = 0xfe };

typedef struct {
    uint8_t active;
    uint16_t rate, period;
    uint32_t deadline, last_sent;
    uint16_t sequence, sent, received, last_received;
    uint8_t length;
} TestStream;

static TestStream test_stream;

static uint8_t request_byte(const uint8_t *packet, unsigned size, unsigned index)
{
    return size > index ? packet[index] : 0;
}

uint8_t stream_request(const uint8_t *request, unsigned size, uint8_t *reply)
{
    uint8_t op = request_byte(request, size, 4);
    uint32_t now = ticks();
    uint8_t payload[MAX_REQUEST];
    memset(payload, 0, sizeof payload);
    payload[0] = op;
    uint8_t length = 2;
    TestStream *s = &test_stream;

    switch (op) {
        case 1: {
            if (size < 10) {
                payload[1] = BAD_LENGTH;
                break;
            }
            uint16_t rate, duration;
            memcpy(&rate, request + 5, sizeof rate);
            memcpy(&duration, request + 7, sizeof duration);
            uint8_t n = request[9];

            if (!rate)
                rate = 1000;
            if (rate > 1000)
                rate = 1000;

            s->active = 1;
            s->rate = rate;
            s->period = 1000 / rate;
            s->deadline = duration ? now + duration : 0;
            s->last_sent = 0;
            s->sequence = 0;
            s->sent = 0;
            s->received = 0;
            s->last_received = 0xffff;

            if (n < STREAM_HEADER)
                n = STREAM_HEADER;
            if (n > MAX_REQUEST)
                n = MAX_REQUEST;
            s->length = n;

            payload[2] = rate;
            payload[3] = rate >> 8;
            length = 4;
            break;
        }
        case 2:
            s->active = 0;
            payload[2] = s->sent;
            payload[3] = s->sent >> 8;
            payload[4] = s->received;
            payload[5] = s->received >> 8;
            length = 6;
            break;
        case 3: {
            if (size < 11) {
                payload[1] = BAD_LENGTH;
                break;
            }
            uint16_t last = request[5] | request[6] << 8;
            ++s->received;
            s->last_received = last;
            return 0; /* The host reads both counters when it stops the stream. */
        }
        case STREAM_DATA: /* Only the device sends data frames. */
        default:
            payload[1] = UNSUPPORTED;
            break;
    }
    legacy_frame(reply, STREAM_COMMAND, payload, length);
    return REPORT_SIZE;
}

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
