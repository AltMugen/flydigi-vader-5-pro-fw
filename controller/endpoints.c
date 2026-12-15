/* UART DMA receive and transmit buffers. */
#include <string.h>
#include "driver.h"
#include "app.h"

u8 uart_reply_buffer[128];
UartReport uart_rx_frame = {.n = 0};
u8 uart_reply_pending;
static UartReport uart_tx_frame;

_attribute_ram_code_sec_ void uart_reply(u8 size, const void *data)
{
    uart_tx_frame.n = size;
    memcpy(uart_tx_frame.payload, data, size);
    uart_send_dma((u8 *)&uart_tx_frame);
}
