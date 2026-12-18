#ifndef MAIN_PROTOCOL_EVENTS_H
#define MAIN_PROTOCOL_EVENTS_H

#include <stdint.h>

enum { STREAM_COMMAND = 0x3c, STREAM_DATA = 0x80, STREAM_HEADER = 13 };

typedef struct {
    uint8_t active;
    uint16_t rate, period;
    uint32_t deadline, last_sent;
    uint16_t sequence, sent, received, last_received;
    uint8_t length;
} TestStream;

extern TestStream test_stream;

uint8_t stream_poll(uint8_t *frame, uint8_t capacity);
uint8_t stream_active(void);
void queue_event(uint8_t group, uint8_t code, uint8_t first, uint8_t second,
                 const void *data, uint8_t size);
uint8_t event_poll(uint8_t *frame, uint8_t capacity);
uint8_t report_changes(uint8_t *frame, uint8_t capacity);

#endif
