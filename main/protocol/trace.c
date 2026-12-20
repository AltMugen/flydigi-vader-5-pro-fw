/* The trace: lines of text for the host, kept in a ring until it reads them. */
#include "protocol/log.h"
#include "protocol/command.h"
#include "protocol/legacy.h"
#include "system/settings.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum { TRACE_REPLY = 0x31 };

enum { TRACE_COUNT = 32, TRACE_LENGTH = 28 };

static char messages[TRACE_COUNT][TRACE_LENGTH];
static uint8_t lengths[TRACE_COUNT];
static uint8_t trace_read_index, trace_write_index, trace_count;
volatile uint16_t trace_flags;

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
    (void)vsnprintf(line, sizeof line, format, args);
    int length = snprintf(messages[index], TRACE_LENGTH, "%s", line);
    if (length < 1 || length >= TRACE_LENGTH)
        length = TRACE_LENGTH - 1;
    lengths[index] = length;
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
