#ifndef MAIN_LINK_UART_H
#define MAIN_LINK_UART_H

#include <stdint.h>

/* USART3, the full-duplex line to the radio chip. Both directions go
 * through DMA and carry frames of REPORT_SIZE bytes. */

/* Called from the USART3 interrupt with a frame that starts with the sync
 * bytes. */
typedef void (*LinkReceiveCallback)(const uint8_t *data, uint32_t length);

void uart3_init(uint32_t baud);
void uart3_write(const uint8_t *bytes, uint16_t size, void (*callback)(void));
void uart3_set_callback(LinkReceiveCallback callback);

#endif
