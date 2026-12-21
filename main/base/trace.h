#ifndef MAIN_TRACE_H
#define MAIN_TRACE_H

#include <stdbool.h>
#include <stdint.h>

/* The bits of the trace flags in the global settings. The host sets them;
 * they are loaded at start-up. */
typedef enum {
    /* trace_log() writes. The rebound filter also traces each decision. */
    TRACE_LOG = 1u << 0,
    TRACE_REBOUND = TRACE_LOG,
    /* The motor stream's counts, once each report period. */
    TRACE_MOTORS = 1u << 1,
    /* Each step of a local remapping gesture. */
    TRACE_REMAP = 1u << 3,
} TraceFlag;

/* Diagnostic text for the host. Any module may write it. The protocol code
 * provides these functions and decides whether a line is sent; a build of
 * one module on its own provides empty ones. */
bool trace_wanted(TraceFlag flag);
uint16_t trace_flags(void);
void trace_output(const char *format, ...);
void trace_log(const char *format, ...);
void queue_notice(const char *format, ...);

#endif
