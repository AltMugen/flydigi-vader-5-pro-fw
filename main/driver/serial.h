#ifndef MAIN_SERIAL_H
#define MAIN_SERIAL_H

/* The old name of driver/link_uart.h, which system/serial.c and
 * protocol/dock_serial.c still include. It also declares the dock's UART,
 * which is in half_duplex.c. */

#include "driver/link_uart.h"
#include <stdint.h>

typedef void (*ReceiveCallback)(const uint8_t *data, uint32_t length);

void uart1_init(uint32_t baud);
void uart1_write(const uint8_t *bytes, uint16_t size);
void uart1_set_callback(ReceiveCallback callback);

#endif
