/* The diagnostics of base/trace.h, discarded. */
#include "base/trace.h"

volatile uint16_t trace_flags;

void trace_output(const char *format, ...)
{
    (void)format;
}

void trace_log(const char *format, ...)
{
    (void)format;
}

void queue_notice(const char *format, ...)
{
    (void)format;
}
