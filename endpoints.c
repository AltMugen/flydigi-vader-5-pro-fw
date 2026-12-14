/* UART framing and USB endpoint writes. */
#include <string.h>
#include "driver.h"
#include "app.h"
#include "b80_registers.h"

u8 previous_report[68];
XInputBuffer xinput;

static inline int write_endpoint(unsigned ep, const u8 *src, u8 n)
{
    if (IRQ_SOURCE & 8) {
        USB_EP_CTRL(ep) = 0;
    } else {
        if (!USB_HOST_CONNECTED)
            USB_EP_CTRL(ep) = 0;
        else {
            if (USB_EP_CTRL(ep) & USB_EP_BUSY)
                return 0;
            USB_EP_PTR(ep) = 0;
            for (u8 i = 0; i < n; i++)
                USB_EP_DATA(ep) = src[i];
            USB_EP_CTRL(ep) = 1;
        }
    }
    return 1;
}

_attribute_ram_code_sec_ void uart_reply(u8 size, const void *data)
{
    uart_out.n = size;
    memcpy(uart_out.payload, data, size);
    uart_send_dma((u8 *)&uart_out);
}

_attribute_ram_code_sec_ u8 byte_sum(const u8 *p, unsigned n)
{
    unsigned i;
    u8 sum = 0;
    for (i = 0; i < n; ++i)
        sum += p[i];
    return sum;
}

int send_other(const u8 *src, u8 n)
{
    return write_endpoint(EP_OTHER, src, n);
}

int send_vendor(const u8 *src, u8 n)
{
    return write_endpoint(EP_VENDOR, src, n);
}

int send_desktop(const u8 *src, u8 n)
{
    return write_endpoint(EP_DESKTOP, src, n);
}

int send_keyboard(u8 mods, const u8 *keys)
{
    u8 msg[9] = {0};
    msg[0] = 1;
    msg[1] = mods;
    msg[3] = keys[0];
    msg[4] = keys[1];
    msg[5] = keys[2];
    msg[6] = keys[3];
    msg[7] = keys[4];
    msg[8] = keys[5];
    return send_desktop(msg, 9);
}

int send_mouse(u8 buttons, int x, int y, int scroll)
{
    u8 msg[5];
    msg[0] = 3;
    if (x > 127)
        x = 127;
    else if (x < -127)
        x = -127;
    if (y > 127)
        y = 127;
    else if (y < -127)
        y = -127;
    if (scroll > 127)
        scroll = 127;
    else if (scroll < -127)
        scroll = -127;
    msg[1] = buttons & 31;
    msg[2] = x;
    msg[3] = y;
    msg[4] = scroll;
    return send_desktop(msg, 5);
}

int send_consumer(u8 buttons)
{
    u8 msg[3] = {0};
    msg[0] = 4;
    msg[1] = buttons;
    return send_desktop(msg, 3);
}

int send_system(u16 buttons)
{
    u8 msg[3];
    msg[0] = 5;
    msg[1] = buttons;
    msg[2] = (buttons >> 8) & 63;
    return send_desktop(msg, 3);
}

void reset_queues(void)
{
    queue_reset(&radio_command_queue);
    queue_reset(&uart_reply_queue);
}
