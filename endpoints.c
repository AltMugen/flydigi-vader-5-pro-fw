/* UART framing and USB endpoint writes. */
#include <string.h>
#include "driver.h"
#include "app.h"

u8 repeat_counter = 0;
u32 repeat_time = 0;
u8 uart_reply_buffer[128] = {0};
u8 output_flags = 0;
UartReport uart_rx_frame = {.n = 0};
u8 uart_reply_pending = 0;
static UartReport uart_tx_frame;

u8 previous_report[68];

static inline int write_endpoint(unsigned ep, const u8 *src, u8 n)
{
    if (reg_irq_src & FLD_IRQ_USB_PWDN_EN) {
        reg_usb_ep_ctrl(ep) = 0;
        return 1;
    }
    if (!reg_usb_host_conn) {
        reg_usb_ep_ctrl(ep) = 0;
        return 1;
    }
    if (usbhw_is_ep_busy(ep))
        return 0;
    usbhw_reset_ep_ptr(ep);
    for (u8 i = 0; i < n; i++)
        usbhw_write_ep_data(ep, src[i]);
    usbhw_data_ep_ack(ep);
    return 1;
}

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
    u8 msg[3 + USB_KEY_COUNT] = {KEYBOARD_ID, mods};
    msg[3] = keys[0];
    msg[4] = keys[1];
    msg[5] = keys[2];
    msg[6] = keys[3];
    msg[7] = keys[4];
    msg[8] = keys[5];
    return send_desktop(msg, sizeof msg);
}

static int clamp_delta(int x)
{
    if (x > 127)
        return 127;
    if (x < -127)
        return -127;
    return x;
}

int send_mouse(u8 buttons, int x, int y, int scroll)
{
    u8 msg[5];
    msg[0] = MOUSE_ID;
    x = clamp_delta(x);
    y = clamp_delta(y);
    scroll = clamp_delta(scroll);
    msg[1] = buttons & 31;
    msg[2] = x;
    msg[3] = y;
    msg[4] = scroll;
    return send_desktop(msg, sizeof msg);
}

int send_consumer(u8 buttons)
{
    u8 msg[3] = {CONSUMER_ID, buttons};
    return send_desktop(msg, sizeof msg);
}

int send_system(u16 buttons)
{
    u8 msg[3] = {SYSTEM_ID, buttons, (buttons >> 8) & 63};
    return send_desktop(msg, sizeof msg);
}

void reset_queues(void)
{
    queue_reset(&radio_command_queue);
    queue_reset(&uart_reply_queue);
}
