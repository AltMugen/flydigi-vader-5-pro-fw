#ifndef MAIN_TEST_STREAM_H
#define MAIN_TEST_STREAM_H

#include <stdbool.h>
#include <stdint.h>

uint8_t stream_request(const uint8_t *request, unsigned size, uint8_t *reply);
uint8_t stream_poll(uint8_t *frame, uint8_t capacity);
bool stream_active(void);

#endif
