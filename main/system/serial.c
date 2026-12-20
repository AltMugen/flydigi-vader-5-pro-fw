#include "driver/board.h"
#include "driver/serial.h"
#include "protocol/transport.h"
#include "usb/hardware.h"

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
    uart1_init(115200);
    uart3_init(1500000);
    uart3_set_callback(receive_frame);
}

void board_usb_init(void)
{
    usb_hardware_init();
}
