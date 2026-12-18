#ifndef MAIN_LOG_H
#define MAIN_LOG_H

#include <stdint.h>

extern volatile uint16_t trace_flags;
void trace_init(void);
uint8_t trace_read(uint8_t discard, uint8_t *frame, uint8_t capacity);
void send_notice(void);
void trace_output(const char *format, ...);
void trace_log(const char *format, ...);
void queue_notice(const char *format, ...);

#endif
