/* UART DMA receive and transmit frames. */
#include <string.h>
#include "driver.h"
#include "app.h"

UartReport uart_rx_frame = {.n = 0};
static UartReport uart_tx_frame;

_attribute_ram_code_sec_ void uart_reply(u8 size, const void *data)
{
    uart_tx_frame.n = size;
    memcpy(uart_tx_frame.payload, data, size);
    uart_send_dma((u8 *)&uart_tx_frame);
}
