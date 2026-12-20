#include "protocol/board_port.h"
#include "driver/dock_uart.h"
#include "driver/link_uart.h"
#include "protocol/transport.h"

enum { DOCK_BAUD = 115200, LINK_BAUD = 1500000 };

void serial_write(uint8_t port, const uint8_t *bytes, uint32_t size, uint8_t flags)
{
    uart3_write(bytes, size, 0);
}

void serial_write_half_duplex(const uint8_t *bytes, uint32_t size, uint8_t flags)
{
    uart1_write(bytes, size);
}

void serial_init(void)
{
    uart1_init(DOCK_BAUD);
    uart3_init(LINK_BAUD);
    uart3_set_callback(receive_frame);
}
