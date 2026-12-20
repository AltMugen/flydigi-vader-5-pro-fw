#ifndef MAIN_PROTOCOL_TRACE_H
#define MAIN_PROTOCOL_TRACE_H

#include "base/trace.h"
#include <stdbool.h>
#include <stdint.h>

/* The ring behind trace_log() and trace_output(), which base/trace.h declares
 * for every module. */
void trace_init(void);
/* Takes the oldest line off the ring. It is dropped if discard is set, and
 * else put into the frame, which is then to be sent. */
bool trace_read(bool discard, uint8_t *frame, uint8_t capacity);

#endif
