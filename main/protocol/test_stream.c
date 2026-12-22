/* The test stream: numbered frames sent at a set rate, so that the host can
 * count what the link loses in each direction. */
#include "protocol/test_stream.h"
#include "base/ram_code.h"
#include "base/wire.h"
#include "protocol/command.h"
#include "protocol/diagnostic_commands.h"
#include "base/clock.h"
#include <stddef.h>
#include <string.h>

/* The first byte of a payload. */
enum {
    STREAM_START = 1, /* answered with the rate that was taken */
    STREAM_STOP = 2,  /* answered with the two counters */
    STREAM_ACK = 3,   /* the sequence number the host saw last; not answered */
    STREAM_DATA = 0x80
};

/* The payloads of the requests, where the frame keeps them. */
enum { STREAM_PAYLOAD = 4 };

typedef struct __attribute__((packed)) {
    uint8_t op; /* STREAM_START */
    uint16_t rate_hz;
    uint16_t duration_ms; /* 0 runs until it is stopped */
    uint8_t length;       /* of the payload of a data frame */
} StartRequest;

typedef struct __attribute__((packed)) {
    uint8_t op; /* STREAM_ACK */
    uint16_t sequence;
    uint8_t unused[4]; /* asked for and not read */
} AckRequest;

/* The reply to a request. It ends after the field that the operation answers
 * with. */
typedef struct __attribute__((packed)) {
    uint8_t op;
    uint8_t status; /* a DiagnosticStatus: DIAGNOSTIC_OK, or what went wrong */
    union {
        uint16_t rate_hz;
        struct __attribute__((packed)) {
            uint16_t sent, received;
        } counters;
    };
} StreamReply;

/* What a data frame starts with. The rest is a pattern that follows the
 * sequence number. */
typedef struct __attribute__((packed)) {
    uint8_t op; /* STREAM_DATA */
    uint16_t sequence;
    uint32_t time_ms;
    uint16_t rate_hz;
    uint16_t last_received, received; /* from the host's STREAM_ACK */
} DataHeader;

_Static_assert(sizeof(StartRequest) == 6 && sizeof(AckRequest) == 7, "test stream requests");
_Static_assert(sizeof(StreamReply) == 6 && sizeof(DataHeader) == 13, "test stream frames");

enum {
    STREAM_HEADER = sizeof(DataHeader),
    MAX_RATE_HZ = 1000,
    MS_PER_SECOND = 1000,
    NONE_RECEIVED = 0xffff
};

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

/* Returns the rate that was taken. */
static uint16_t start_stream(const StartRequest *request)
{
    uint32_t now = ticks();
    uint16_t rate = request->rate_hz;
    uint16_t duration = request->duration_ms;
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
    s->length = data_length(request->length);
    return rate;
}

uint8_t stream_request(const uint8_t *request, unsigned size, uint8_t *reply)
{
    const uint8_t *payload = request + STREAM_PAYLOAD;
    StreamReply result = {.op = size > STREAM_PAYLOAD ? payload[0] : 0};
    uint8_t length = offsetof(StreamReply, rate_hz);
    TestStream *s = &test_stream;

    switch (result.op) {
        case STREAM_START:
            if (size < STREAM_PAYLOAD + sizeof(StartRequest)) {
                result.status = DIAGNOSTIC_INVALID;
                break;
            }
            result.rate_hz = start_stream((const StartRequest *)payload);
            length += sizeof result.rate_hz;
            break;
        case STREAM_STOP:
            s->active = false;
            result.counters.sent = s->sent;
            result.counters.received = s->received;
            length += sizeof result.counters;
            break;
        case STREAM_ACK:
            if (size < STREAM_PAYLOAD + sizeof(AckRequest)) {
                result.status = DIAGNOSTIC_INVALID;
                break;
            }
            ++s->received;
            s->last_received = ((const AckRequest *)payload)->sequence;
            return 0;     /* The host reads both counters when it stops the stream. */
        case STREAM_DATA: /* Only the device sends data frames. */
        default:
            result.status = DIAGNOSTIC_UNKNOWN;
            break;
    }
    legacy_frame(reply, LEGACY_TEST_STREAM, &result, length);
    return REPORT_SIZE;
}

RAM_CODE uint8_t stream_poll(uint8_t *frame, uint8_t capacity)
{
    TestStream *s = &test_stream;
    if (capacity < REPORT_SIZE || !s->active)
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
    *(DataHeader *)data = (DataHeader){
        .op = STREAM_DATA,
        .sequence = s->sequence,
        .time_ms = now,
        .rate_hz = s->rate,
        .last_received = s->last_received,
        .received = s->received,
    };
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
