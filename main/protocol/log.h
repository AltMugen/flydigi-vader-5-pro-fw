#ifndef MAIN_LOG_H
#define MAIN_LOG_H

#include "base/trace.h"
#include <stdint.h>

void trace_init(void);
uint8_t trace_read(uint8_t discard, uint8_t *frame, uint8_t capacity);
void send_notice(void);

#endif
