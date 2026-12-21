/* The trace: lines of text for the host, kept in a ring until it reads them. */
#include "protocol/trace.h"
#include "base/trace.h"
#include "base/wire.h"
#include "protocol/diagnostic_commands.h"
#include "system/settings.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum { TRACE_COUNT = 32, TRACE_LENGTH = 28 };

/* The ring: count lines, the oldest at read_index. flags are the TraceFlag
 * bits that trace_init() loads from the settings. */
static struct {
    char messages[TRACE_COUNT][TRACE_LENGTH];
    uint8_t lengths[TRACE_COUNT];
    uint8_t read_index, write_index, count;
    uint16_t flags;
} ring;

/* A full trace queue drops its oldest message, even if the host has
 * not yet requested it. */
static void append_trace(const char *format, va_list args)
{
    if (ring.count >= TRACE_COUNT) {
        ring.read_index = (ring.read_index + 1) % TRACE_COUNT;
        --ring.count;
    }
    ++ring.count;
    uint8_t index = ring.write_index;
    ring.write_index = (ring.write_index + 1) % TRACE_COUNT;
    char line[TRACE_LENGTH];
    (void)vsnprintf(line, sizeof line, format, args);
    int length = snprintf(ring.messages[index], TRACE_LENGTH, "%s", line);
    if (length < 1 || length >= TRACE_LENGTH)
        length = TRACE_LENGTH - 1;
    ring.lengths[index] = length;
}

void trace_init(void)
{
    uint16_t flags;
    memcpy(&flags, &settings()->global.trace_flags, sizeof flags);
    ring.flags = flags;
}

bool trace_wanted(TraceFlag flag)
{
    return ring.flags & flag;
}

uint16_t trace_flags(void)
{
    return ring.flags;
}

void trace_log(const char *format, ...)
{
    if (!format || !trace_wanted(TRACE_LOG))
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

bool trace_read(bool discard, uint8_t *frame, uint8_t capacity)
{
    if (!ring.count)
        return false;
    if (discard) {
        ring.read_index = (ring.read_index + 1) % TRACE_COUNT;
        --ring.count;
    } else {
        if (!frame || capacity < REPORT_SIZE)
            return false;
        uint8_t index = ring.read_index;
        ring.read_index = (ring.read_index + 1) % TRACE_COUNT;
        --ring.count;
        legacy_frame(frame, LEGACY_TRACE, ring.messages[index], ring.lengths[index]);
        return true;
    }
    return false;
}
