#include "diagnostics.h"
#include "legacy.h"
#include "events.h"
#include "command.h"
#include "log.h"
#include "system/settings.h"
#include "driver/delay.h"
#include <string.h>

static const char trace_core_inject[] = "CORE inj a%02X op%02X st%02X";
static const char trace_system_version[] = "mbx S Ver %04X %s";
static const char firmware_build[] = "V7228 17:29:39";

enum {
    SYSTEM_QUERY = 0x30, DIAGNOSTIC_REQUEST = 0x34, DIAGNOSTIC_REPLY = 0x35,
    VERSION = 0x7228, BUILD_LENGTH = sizeof firmware_build - 1
};
enum { BAD_LENGTH = 0xfd, UNSUPPORTED = 0xfe, DIAGNOSTIC_SIZE = MAX_REQUEST - 3 };

void legacy_frame(uint8_t *frame, uint8_t command, const void *payload, uint8_t size)
{
    memset(frame, 0, REPORT_SIZE);
    frame[0] = 0x5a;
    frame[1] = 0xa5;
    frame[2] = command;
    frame[3] = size;
    if (payload && size)
        memcpy(frame + 4, payload, size > MAX_REQUEST ? MAX_REQUEST : size);
    frame[REPORT_SIZE - 1] = frame_checksum(frame);
}

static void snapshot_request(const uint8_t *request, unsigned size, uint8_t *out,
                             uint8_t *written, uint8_t *status)
{
    if (size < 7) {
        *status = BAD_LENGTH;
    } else {
        *status = snapshot(request[6], request + 7, size - 7, out, DIAGNOSTIC_SIZE, written);
    }
}

static void inject_request(const uint8_t *request, unsigned size, uint8_t *out,
                           uint8_t *written, uint8_t *status)
{
    if (size < 8) {
        *status = BAD_LENGTH;
    } else {
        *status = inject(request[6], request[7], request + 8, size - 8, out,
                         DIAGNOSTIC_SIZE, written);
        trace_log(trace_core_inject, request[6], request[7], *status);
    }
}

static uint8_t subscribe_request(const uint8_t *request, unsigned size)
{
    if (size < 9)
        return BAD_LENGTH;
    return subscribe(request[6], request[7], request[8]);
}

static uint8_t request_byte(const uint8_t *packet, unsigned size, unsigned index)
{
    return size > index ? packet[index] : 0;
}

static uint8_t dispatch_group(Diagnostic *read, uint8_t op, const uint8_t *request,
                              unsigned size, uint8_t *payload)
{
    uint8_t written = 0;
    payload[2] = read(op, request, size, payload + 3, DIAGNOSTIC_SIZE, &written);
    return 3 + written;
}

/* The first three reply bytes carry the group, operation and status. */
static uint8_t read_diagnostics(const uint8_t *request, unsigned size, uint8_t *reply)
{
    uint8_t group = request_byte(request, size, 4);
    uint8_t op = request_byte(request, size, 5);
    uint8_t payload[MAX_REQUEST];
    memset(payload, 0, sizeof payload);
    payload[0] = group;
    payload[1] = op;
    uint8_t length = 3;

    switch (group) {
    case 0: {
        uint8_t written = 0;
        uint8_t result = UNSUPPORTED;
        if (op == 0x80) {
            snapshot_request(request, size, payload + 3, &written, &result);
        } else if (op == 0x81) {
            inject_request(request, size, payload + 3, &written, &result);
        } else if (op == 0x82) {
            result = subscribe_request(request, size);
        }
        payload[2] = result;
        length = 3 + written;
        break;
    }
    case 1:
        length = dispatch_group(read_settings, op, request, size, payload);
        break;
    case 8:
        length = dispatch_group(read_group8, op, request, size, payload);
        break;
    case 9:
        length = dispatch_group(read_group9, op, request, size, payload);
        break;
    default:
        payload[2] = UNSUPPORTED;
        break;
    }
    legacy_frame(reply, DIAGNOSTIC_REPLY, payload, length);
    return REPORT_SIZE;
}

static uint8_t read_system(const uint8_t *request, unsigned size, uint8_t *reply)
{
    uint8_t op = request_byte(request, size, 4);
    uint8_t payload[MAX_REQUEST];
    memset(payload, 0, sizeof payload);
    uint8_t length = 2;

    switch (op) {
    case 1: {
        /* Echo up to two bytes, padding a short request with zeros. */
        uint8_t first = size > 5 ? request[5] : 0;
        uint8_t second = size > 6 ? request[6] : 0;
        payload[0] = op;
        payload[2] = first;
        payload[3] = second;
        length = 4;
        break;
    }
    case 2:
        payload[0] = op;
        payload[2] = VERSION & 0xff;
        payload[3] = VERSION >> 8;
        payload[4] = BUILD_LENGTH;
        memcpy(payload + 5, firmware_build, BUILD_LENGTH);
        trace_log(trace_system_version, VERSION, firmware_build);
        length = 5 + BUILD_LENGTH;
        break;
    case 6: {
        uint16_t flags = trace_flags;
        payload[0] = op;
        payload[2] = flags;
        payload[3] = flags >> 8;
        length = 4;
        break;
    }
    case 7: {
        uint8_t suppressed = settings()->global.suppress_trace ? 2 : 0;
        payload[0] = op;
        payload[1] = 0;
        payload[2] = suppressed;
        length = 3;
        break;
    }
    default:
        payload[0] = op;
        payload[1] = UNSUPPORTED;
        break;
    }
    legacy_frame(reply, SYSTEM_QUERY, payload, length);
    return REPORT_SIZE;
}

static uint8_t stream_request(const uint8_t *request, unsigned size, uint8_t *reply)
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
        return 0;  /* The host reads both counters when it stops the stream. */
    }
    case STREAM_DATA:
        /* Only the device sends data frames. */
        payload[1] = UNSUPPORTED;
        break;
    default:
        payload[1] = UNSUPPORTED;
        break;
    }
    legacy_frame(reply, STREAM_COMMAND, payload, length);
    return REPORT_SIZE;
}

static uint8_t unsupported_request(const uint8_t *request, unsigned size, uint8_t *reply)
{
    uint8_t group = request_byte(request, size, 4);
    uint8_t op = request_byte(request, size, 5);
    uint8_t payload[MAX_REQUEST];
    memset(payload, 0, sizeof payload);
    payload[0] = group;
    payload[1] = op;
    payload[2] = UNSUPPORTED;
    legacy_frame(reply, 0x37, payload, 3);
    return REPORT_SIZE;
}

int handle_legacy(const uint8_t *request, unsigned size, uint8_t *reply, unsigned capacity)
{
    if (!request || size < 4 || !reply || capacity < REPORT_SIZE)
        return 0;
    if (request[0] != 0x5a || request[1] != 0xa5)
        return 0;

    uint8_t cmd = request[2];
    switch (cmd) {
    case SYSTEM_QUERY:
        return read_system(request, size, reply);
    case DIAGNOSTIC_REQUEST:
        return read_diagnostics(request, size, reply);
    case 0x37:
        return unsupported_request(request, size, reply);
    case STREAM_COMMAND:
        return stream_request(request, size, reply);
    default: {
        uint8_t status = UNSUPPORTED;
        legacy_frame(reply, cmd, &status, 1);
        return REPORT_SIZE;
    }
    }
}
