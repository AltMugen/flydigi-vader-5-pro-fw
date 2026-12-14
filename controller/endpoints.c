/* UART framing and USB endpoint writes. */
#include <string.h>
#include "driver.h"
#include "app.h"
#include "usb_endpoint.h"

u8 repeat_counter = 0;
u32 repeat_time = 0;
u8 uart_reply_buffer[128] = {0};
u8 output_flags = 0;
UartReport uart_rx_frame = {.n = 0};
u8 uart_reply_pending = 0;
static UartReport uart_tx_frame;

_attribute_ram_code_sec_ void uart_reply(u8 size, const void *data)
{
    uart_tx_frame.n = size;
    memcpy(uart_tx_frame.payload, data, size);
    uart_send_dma((u8 *)&uart_tx_frame);
}

_attribute_ram_code_sec_ u8 byte_sum(const u8 *p, unsigned n)
{
    unsigned i;
    u8 sum = 0;
    for (i = 0; i < n; ++i)
        sum += p[i];
    return sum;
}

int send_controller(const u8 *src, u8 n)
{
    return write_endpoint(EP_CONTROLLER, src, n);
}
