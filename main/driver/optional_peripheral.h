#ifndef MAIN_OPTIONAL_PERIPHERAL_H
#define MAIN_OPTIONAL_PERIPHERAL_H

#include <stdbool.h>
#include <stdint.h>

uint8_t wake_checksum(const uint8_t *data, uint16_t size);
void wake_exchange(const uint8_t *request, uint8_t size, uint8_t *reply, uint8_t capacity,
                   uint32_t timeout);
bool send_indication(uint8_t code);
bool indication_available(const void *frame);
uint8_t peripheral_status(void);

#endif
