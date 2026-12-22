#ifndef MAIN_LINK_UART_H
#define MAIN_LINK_UART_H

#include <stdint.h>

/* USART3, the full-duplex line to the radio chip. Both directions go
 * through DMA and carry frames of REPORT_SIZE bytes. */

/* Called from the USART3 interrupt with a frame that starts with the sync
 * bytes. */
typedef void (*LinkReceiveCallback)(const uint8_t *data, uint32_t length);

void uart3_init(uint32_t baud);
/* Starts sending the REPORT_SIZE bytes at bytes, whatever size says, and calls
 * callback, if there is one, without waiting for the end. The bytes are copied:
 * the caller may change them at once. A frame that is still going out, which
 * takes 213 us at 1.5 Mbit/s, is cut short. Passes of the main loop start 1 ms
 * apart. Only the pass after one that ran late starts at once, and then the
 * frames are one pass apart, on the cable about 330 us. */
void uart3_write(const uint8_t *bytes, uint16_t size, void (*callback)(void));
void uart3_set_callback(LinkReceiveCallback callback);

#endif
