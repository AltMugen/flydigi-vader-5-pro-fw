#ifndef MAIN_DOCK_UART_H
#define MAIN_DOCK_UART_H

#include <stdint.h>

/* USART1, the single-wire line to the dock. It listens through DMA and turns
 * the line around for as long as a write takes. */

/* Called from the USART1 interrupt with one complete dock frame. */
typedef void (*DockReceiveCallback)(const uint8_t *data, uint32_t length);

void uart1_init(uint32_t baud);
void uart1_write(const uint8_t *bytes, uint16_t size);
void uart1_set_callback(DockReceiveCallback callback);

#endif
