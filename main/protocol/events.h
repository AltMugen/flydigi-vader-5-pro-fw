#ifndef MAIN_PROTOCOL_EVENTS_H
#define MAIN_PROTOCOL_EVENTS_H

#include <stdint.h>

void queue_event(uint8_t group, uint8_t code, uint8_t arg0, uint8_t arg1, const void *data,
                 uint8_t size);
uint8_t event_poll(uint8_t *frame, uint8_t capacity);

#endif
