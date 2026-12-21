/* The diagnostics of base/trace.h, discarded. */
#include "base/trace.h"

/* What trace_wanted() and trace_flags() answer; a test may set it. */
uint16_t native_trace_flags;

bool trace_wanted(TraceFlag flag)
{
    return native_trace_flags & flag;
}

uint16_t trace_flags(void)
{
    return native_trace_flags;
}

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
