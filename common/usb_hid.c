/* USB HID reports for the vendor and desktop interfaces. */
#include "driver.h"
#include "app.h"
#include "usb_endpoint.h"

#ifdef F5_DONGLE
u8 last_radio_report[REPORT_SIZE];
u8 reserved_after_report[72];
#endif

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
