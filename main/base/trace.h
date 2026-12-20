#ifndef MAIN_TRACE_H
#define MAIN_TRACE_H

#include <stdint.h>

/* Diagnostic text for the host. Any module may write it. The protocol code
 * provides these functions and decides whether a line is sent; a build of
 * one module on its own provides empty ones. */
extern volatile uint16_t trace_flags;
void trace_output(const char *format, ...);
void trace_log(const char *format, ...);
void queue_notice(const char *format, ...);

#endif
