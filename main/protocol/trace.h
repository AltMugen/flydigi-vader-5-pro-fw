#ifndef MAIN_PROTOCOL_TRACE_H
#define MAIN_PROTOCOL_TRACE_H

#include "base/trace.h"
#include <stdint.h>

/* The ring behind trace_log() and trace_output(), which base/trace.h declares
 * for every module. */
void trace_init(void);
uint8_t trace_read(uint8_t discard, uint8_t *frame, uint8_t capacity);

/* Defined in notices.c, which has no header of its own yet. */
void send_notice(void);

#endif
