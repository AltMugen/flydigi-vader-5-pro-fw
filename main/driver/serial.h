#ifndef MAIN_SERIAL_H
#define MAIN_SERIAL_H

#include <stdint.h>

typedef void (*ReceiveCallback)(const uint8_t *data, uint32_t length);

void uart1_init(uint32_t baud);
void uart1_write(const uint8_t *bytes, uint16_t size);
void uart1_set_callback(ReceiveCallback callback);
void debug_putc(uint8_t byte);
void uart3_init(uint32_t baud);
void uart3_write(const uint8_t *bytes, uint16_t size, void (*callback)(void));
void uart3_set_callback(ReceiveCallback callback);

#endif
