/* The test stream: numbered frames sent at a set rate, so that the host can
 * count what the link loses in each direction. */
#include "protocol/test_stream.h"
#include "base/wire.h"
#include "protocol/command.h"
#include "protocol/diagnostic_commands.h"
#include "base/clock.h"
#include "base/bytes.h"
#include <string.h>

/* Where a request keeps its operation and that operation's arguments. */
enum { STREAM_OP = 4, STREAM_ARGS = 5 };

enum {
    STREAM_START = 1, /* rate in Hz, duration in ms, frame length */
    STREAM_STOP = 2,  /* answered with the two counters */
    STREAM_ACK = 3,   /* the sequence number the host saw last; not answered */
    STREAM_DATA = 0x80
};

enum { STREAM_HEADER = 13, MAX_RATE_HZ = 1000, MS_PER_SECOND = 1000, NONE_RECEIVED = 0xffff };

/* The test in tests/test_reports.py writes this struct as bytes, so its
 * layout is fixed. */
typedef struct {
    bool active;
    uint16_t rate, period;
    uint32_t deadline, last_sent;
    uint16_t sequence, sent, received, last_received;
    uint8_t length;
} TestStream;

static TestStream test_stream;

/* A data frame is at least its header and at most a full payload. */
static uint8_t data_length(uint8_t length)
{
    if (length < STREAM_HEADER)
        return STREAM_HEADER;
    if (length > MAX_REQUEST)
        return MAX_REQUEST;
    return length;
}

/* Fills the reply with the rate that was taken and returns its length. */
static uint8_t start_stream(const uint8_t *args, uint32_t now, uint8_t *payload)
{
    uint16_t rate = get_le16(args);
    uint16_t duration = get_le16(args + 2);
    if (!rate || rate > MAX_RATE_HZ)
        rate = MAX_RATE_HZ;

    TestStream *s = &test_stream;
    s->active = true;
    s->rate = rate;
    s->period = MS_PER_SECOND / rate;
    s->deadline = duration ? now + duration : 0;
    s->last_sent = 0;
    s->sequence = 0;
    s->sent = 0;
    s->received = 0;
    s->last_received = NONE_RECEIVED;
    s->length = data_length(args[4]);

    put_le16(payload + 2, rate);
    return 4;
}

/* The reply starts with the operation and a status byte, which stays zero
 * unless the request is turned down. */
uint8_t stream_request(const uint8_t *request, unsigned size, uint8_t *reply)
{
    uint8_t op = size > STREAM_OP ? request[STREAM_OP] : 0;
    const uint8_t *args = request + STREAM_ARGS;
    uint32_t now = ticks();
    uint8_t payload[MAX_REQUEST];
    memset(payload, 0, sizeof payload);
    payload[0] = op;
    uint8_t length = 2;
    TestStream *s = &test_stream;

    switch (op) {
        case STREAM_START:
            if (size < STREAM_ARGS + 5) {
                payload[1] = DIAGNOSTIC_INVALID;
                break;
            }
            length = start_stream(args, now, payload);
            break;
        case STREAM_STOP:
            s->active = false;
            put_le16(payload + 2, s->sent);
            put_le16(payload + 4, s->received);
            length = 6;
            break;
        case STREAM_ACK:
            /* Six argument bytes are asked for and the first two are read. */
            if (size < STREAM_ARGS + 6) {
                payload[1] = DIAGNOSTIC_INVALID;
                break;
            }
            ++s->received;
            s->last_received = get_le16(args);
            return 0;     /* The host reads both counters when it stops the stream. */
        case STREAM_DATA: /* Only the device sends data frames. */
        default:
            payload[1] = DIAGNOSTIC_UNKNOWN;
            break;
    }
    legacy_frame(reply, LEGACY_TEST_STREAM, payload, length);
    return REPORT_SIZE;
}

uint8_t stream_poll(uint8_t *frame, uint8_t capacity)
{
    TestStream *s = &test_stream;
    if (!frame || capacity < REPORT_SIZE || !s->active)
        return 0;
    uint32_t now = ticks();
    if (s->deadline && (int32_t)(now - s->deadline) >= 0) {
        s->active = false;
        return 0;
    }
    if (s->last_sent && now - s->last_sent < s->period)
        return 0;

    s->last_sent = now;
    uint8_t data[MAX_REQUEST];
    memset(data, 0, sizeof data);
    data[0] = STREAM_DATA;
    put_le16(data + 1, s->sequence);
    put_le32(data + 3, now);
    put_le16(data + 7, s->rate);
    put_le16(data + 9, s->last_received);
    put_le16(data + 11, s->received);
    /* The rest of the frame is a pattern that follows the sequence number. */
    uint8_t length = data_length(s->length);
    for (uint8_t i = STREAM_HEADER; i < length; ++i)
        data[i] = s->sequence + i;
    ++s->sequence;
    ++s->sent;
    legacy_frame(frame, LEGACY_TEST_STREAM, data, length);
    return REPORT_SIZE;
}

bool stream_active(void)
{
    return test_stream.active;
}
