#include "command.h"
#include "diagnostics.h"
#include "events.h"
#include "keyboard.h"
#include "legacy.h"
#include "log.h"
#include "driver/delay.h"
#include "system/settings.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static const char trace_core_inject[] = "CORE inj a%02X op%02X st%02X";
static const char trace_system_version[] = "mbx S Ver %04X %s";
static const char firmware_build[] = "V7228 17:29:39";

enum {
    SYSTEM_QUERY = 0x30,
    TRACE_REPLY = 0x31,
    DIAGNOSTIC_REQUEST = 0x34,
    DIAGNOSTIC_REPLY = 0x35,
    EVENT_REPLY = 0x36,
    UNSUPPORTED_REPLY = 0x37,
    STREAM_COMMAND = 0x3c
};
enum { VERSION = 0x7228, BUILD_LENGTH = sizeof firmware_build - 1 };
enum { STREAM_DATA = 0x80, STREAM_HEADER = 13 };
enum { BAD_LENGTH = 0xfd, UNSUPPORTED = 0xfe, DIAGNOSTIC_SIZE = MAX_REQUEST - 3 };

/* The legacy input queries read a snapshot saved by the scheduler. */
static Inputs latest, reported;

static uint8_t legacy_controls[12];
static uint8_t legacy_feedback[4];
static uint8_t legacy_keyboard[8];

enum { TRACE_COUNT = 32, TRACE_LENGTH = 28 };

static char messages[TRACE_COUNT][TRACE_LENGTH];
static uint8_t lengths[TRACE_COUNT];
static uint8_t trace_read_index, trace_write_index, trace_count;
volatile uint16_t trace_flags;

typedef struct {
    uint8_t active;
    uint16_t rate, period;
    uint32_t deadline, last_sent;
    uint16_t sequence, sent, received, last_received;
    uint8_t length;
} TestStream;

enum { EVENT_COUNT = 16 };

typedef struct {
    uint8_t group, code, first, second;
    uint8_t data[22], size;
} Event;

static Event events[EVENT_COUNT];
static uint8_t event_read_index, event_write_index, event_count;
static TestStream test_stream;

static uint8_t previous_key, previous_buttons, previous_consumer;
static uint16_t previous_system;

/* A full trace queue drops its oldest message, even if the host has
 * not yet requested it. */
static void append_trace(const char *format, va_list args)
{
    if (trace_count >= TRACE_COUNT) {
        trace_read_index = (trace_read_index + 1) % TRACE_COUNT;
        --trace_count;
    }
    ++trace_count;
    uint8_t index = trace_write_index;
    trace_write_index = (trace_write_index + 1) % TRACE_COUNT;
    char line[TRACE_LENGTH];
    vsnprintf(line, sizeof line, format, args);
    int length = snprintf(messages[index], TRACE_LENGTH, "%s", line);
    if (length < 1 || length >= TRACE_LENGTH)
        length = TRACE_LENGTH - 1;
    lengths[index] = length;
}

static void put16(uint8_t *out, uint16_t value)
{
    out[0] = value;
    out[1] = value >> 8;
}

static uint8_t first_change(uint8_t changed)
{
    for (uint8_t i = 0; i < 8; ++i) {
        uint8_t bit = 1u << i;
        if (changed & bit)
            return bit;
    }
    return 0;
}

/* Controls and motor feedback describe the current frame. Keyboard and
 * system reports encode a single transition since the previous frame. */
void update_legacy_reports(const Inputs *inputs)
{
    const Controls *c = &inputs->controls;
    const MappedControls *m = &c->mapped;
    put16(legacy_controls + 0, m->buttons);
    put16(legacy_controls + 2, m->sticks[0]);
    put16(legacy_controls + 4, m->sticks[1]);
    put16(legacy_controls + 6, m->sticks[2]);
    put16(legacy_controls + 8, m->sticks[3]);
    legacy_controls[10] = m->lt;
    legacy_controls[11] = m->rt;
    legacy_feedback[0] = m->left;
    legacy_feedback[1] = m->right;
    legacy_feedback[2] = c->left;
    legacy_feedback[3] = c->right;

    const KeyboardMouse *k = &c->keyboard;
    uint8_t *event = legacy_keyboard;
    uint8_t flags = k->flags;
    memset(event, 0, sizeof legacy_keyboard);
    if (flags & KEYBOARD) {
        uint8_t key, down;
        if (k->keys[0]) {
            key = k->keys[0];
            down = 1;
        } else {
            key = previous_key;
            down = 0;
        }
        previous_key = k->keys[0];
        event[0] = 1;
        event[1] = down;
        event[2] = key;
        event[3] = k->modifiers;
    } else if (flags & MOUSE) {
        /* Report just the lowest changed bit, but remember every button. */
        uint8_t changed = k->mouse_buttons ^ previous_buttons;
        uint8_t mask = first_change(changed);
        if (mask) {
            event[0] = 2;
            event[1] = (k->mouse_buttons & mask) != 0;
            event[2] = mask;
            event[3] = k->mouse_buttons;
        }
        previous_buttons = k->mouse_buttons;
    } else if (flags & CONSUMER_CONTROL) {
        uint8_t key, down;
        if (k->consumer_keys) {
            key = k->consumer_keys;
            down = 1;
        } else {
            key = previous_consumer;
            down = 0;
        }
        previous_consumer = k->consumer_keys;
        event[0] = 3;
        event[1] = down;
        event[2] = key;
    } else if (flags & SYSTEM_CONTROL) {
        uint16_t key;
        uint8_t down;
        if (!k->system_keys) {
            key = previous_system;
            down = 0;
        } else {
            key = k->system_keys;
            down = 1;
        }
        previous_system = k->system_keys;
        event[0] = 4;
        event[1] = down;
        put16(event + 2, key);
    }

    event[4] = mouse_delta(k->dx);
    event[5] = mouse_delta(k->dy);
    uint8_t moving = 0;
    if ((k->dx | k->dy) != 0)
        moving = 1;
    event[6] = moving;
    save_keyboard(k);
}

void trace_init(void)
{
    uint16_t flags;
    memcpy(&flags, &settings()->global.trace_flags, sizeof flags);
    trace_flags = flags;
}

void trace_log(const char *format, ...)
{
    if (!format || !(trace_flags & 1))
        return;
    va_list args;
    va_start(args, format);
    append_trace(format, args);
    va_end(args);
}

void trace_output(const char *format, ...)
{
    if (!format)
        return;
    va_list args;
    va_start(args, format);
    append_trace(format, args);
    va_end(args);
}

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

void save_inputs(const Inputs *inputs)
{
    if (!inputs)
        return;
    latest = *inputs;
    reported = *inputs;
    if (inputs->controls.mapped.valid)
        update_legacy_reports(inputs);
}

static void snapshot_request(const uint8_t *request, unsigned size, uint8_t *out, uint8_t *written,
                             uint8_t *status)
{
    if (size < 7) {
        *status = BAD_LENGTH;
    } else {
        *status = snapshot(request[6], request + 7, size - 7, out, DIAGNOSTIC_SIZE, written);
    }
}

static void inject_request(const uint8_t *request, unsigned size, uint8_t *out, uint8_t *written,
                           uint8_t *status)
{
    if (size < 8) {
        *status = BAD_LENGTH;
    } else {
        *status =
            inject(request[6], request[7], request + 8, size - 8, out, DIAGNOSTIC_SIZE, written);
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

static uint8_t dispatch_group(Diagnostic *read, uint8_t op, const uint8_t *request, unsigned size,
                              uint8_t *payload)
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
            return 0; /* The host reads both counters when it stops the stream. */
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
    legacy_frame(reply, UNSUPPORTED_REPLY, payload, 3);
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

uint8_t trace_read(uint8_t discard, uint8_t *frame, uint8_t capacity)
{
    if (!trace_count)
        return 0;
    if (discard) {
        trace_read_index = (trace_read_index + 1) % TRACE_COUNT;
        --trace_count;
    } else {
        if (!frame || capacity < REPORT_SIZE)
            return 0;
        uint8_t index = trace_read_index;
        trace_read_index = (trace_read_index + 1) % TRACE_COUNT;
        --trace_count;
        legacy_frame(frame, TRACE_REPLY, messages[index], lengths[index]);
        return 1;
    }
    return 0;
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

const Inputs *latest_inputs(void)
{
    return &latest;
}

const Inputs *reported_inputs(void)
{
    return &reported;
}

uint8_t read_legacy_controls(uint8_t *out, uint8_t capacity)
{
    if (!out || capacity < sizeof legacy_controls)
        return 0;
    memcpy(out, legacy_controls, sizeof legacy_controls);
    return sizeof legacy_controls;
}

uint8_t read_legacy_feedback(uint8_t *out, uint8_t capacity)
{
    if (!out || capacity < sizeof legacy_feedback)
        return 0;
    memcpy(out, legacy_feedback, sizeof legacy_feedback);
    return sizeof legacy_feedback;
}

uint8_t read_legacy_keyboard(uint8_t *out, uint8_t capacity)
{
    if (!out || capacity < sizeof legacy_keyboard)
        return 0;
    memcpy(out, legacy_keyboard, sizeof legacy_keyboard);
    return sizeof legacy_keyboard;
}
