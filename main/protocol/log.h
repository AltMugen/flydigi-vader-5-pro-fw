#ifndef MAIN_LOG_H
#define MAIN_LOG_H

#include <stdint.h>

extern uint16_t trace_flags;
void trace_output(const char *format, ...);
void trace_log(const char *format, ...);
void queue_notice(const char *format, ...);

#endif
