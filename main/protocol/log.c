#include "log.h"
#include "legacy.h"
#include "command.h"
#include "system/settings.h"
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

enum { TRACE_COUNT = 32, TRACE_LENGTH = 28 };

static char messages[TRACE_COUNT][TRACE_LENGTH];
static uint8_t lengths[TRACE_COUNT];
static uint8_t read_index, write_index, count;
volatile uint16_t trace_flags;
extern const char trace_string_format[];

static void append_trace(const char *format, va_list args)
{
    if (count >= TRACE_COUNT) {
        read_index = (read_index + 1) % TRACE_COUNT;
        --count;
    }
    ++count;
    uint8_t index = write_index;
    write_index = (write_index + 1) % TRACE_COUNT;
    char line[TRACE_LENGTH];
    vsnprintf(line, sizeof line, format, args);
    int length = snprintf(messages[index], TRACE_LENGTH, trace_string_format, line);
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
    if (!count)
        return 0;
    if (discard) {
        read_index = (read_index + 1) % TRACE_COUNT;
        --count;
    } else {
        if (!frame || capacity < REPORT_SIZE)
            return 0;
        uint8_t index = read_index;
        read_index = (read_index + 1) % TRACE_COUNT;
        --count;
        legacy_frame(frame, 0x31, messages[index], lengths[index]);
        return 1;
    }
    return 0;
}
