#ifndef MAIN_PROTOCOL_EVENTS_H
#define MAIN_PROTOCOL_EVENTS_H

#include <stdint.h>

uint8_t stream_request(const uint8_t *request, unsigned size, uint8_t *reply);
uint8_t stream_poll(uint8_t *frame, uint8_t capacity);
uint8_t stream_active(void);
void queue_event(uint8_t group, uint8_t code, uint8_t first, uint8_t second, const void *data,
                 uint8_t size);
uint8_t event_poll(uint8_t *frame, uint8_t capacity);
uint8_t report_changes(uint8_t *frame, uint8_t capacity);

#endif
