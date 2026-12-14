/* USB setup packets, control transfers and endpoint initialization. */
#include "driver.h"
#include "app.h"
#include "b80_registers.h"

u8 output_byte;
u8 reserved_after_output[8];
u8 feature_bytes[8], endpoint_state[8];

enum {
    USB_GET_DESCRIPTOR = 6,
    USB_SET_FEATURE = 3,
    USB_SET_INTERFACE = 11,
    DESC_DEVICE = 1,
    DESC_CONFIG = 2,
    DESC_STRING = 3,
    DESC_QUALIFIER = 6,
    DESC_HID = 0x21,
    DESC_REPORT = 0x22,
    STRING_OS = 0xee,
    HID_GET_REPORT = 1,
    HID_GET_IDLE = 2,
    HID_GET_PROTOCOL = 3,
    HID_SET_REPORT = 9,
    HID_SET_IDLE = 10,
    HID_SET_PROTOCOL = 11,
    HID_OUTPUT = 2,
    HID_FEATURE = 3,
    CTRL_DATA_ACK = 1,
    CTRL_DATA_STALL = 2,
    CTRL_STATUS_ACK = 4,
    CTRL_STATUS_STALL = 8
};

typedef struct {
    u8 type, request;
    u16 value, index, length;
} Setup;

typedef char check_setup_size[sizeof(Setup) == EP_CONTROL_SIZE ? 1 : -1];

static u8 usb_configured;
static u8 hid_idle_rate;
static UsbCallback set_report_callback;
static u16 ep_requested;
static u8 interface_delay;
static u8 hid_protocol_mode;
static u16 ep0_sent;
static Setup setup;
static u16 ep_bytes_remaining;
static int request_error;
static const u8 *ep_src;
static u16 ep_total_len;

extern const u8 *interface_descriptor(u8, u16 *), *report_descriptor(u8, u16 *);
#define DECL(field)                                                                                \
    extern const u8 *get_##field(void);                                                            \
    extern u16 size_##field(void)
DECL(os_string);
DECL(qualifier);
DECL(os_header);
DECL(os_compat);
DECL(xinput_caps);
DECL(xinput_zero);
DECL(device);
DECL(configuration);
DECL(language);
DECL(manufacturer);
DECL(serial);
DECL(product);

static inline void receive_out(unsigned flags, int ep)
{
    const int bit = 1 << ep;
    if (!(flags & bit))
        return;
    u8 buf[32];
    USB_IRQ = bit;
    u8 n = USB_EP_PTR(ep);
    USB_EP_PTR(ep) = 0;
    for (u8 i = 0; i < n; i++)
        buf[i] = USB_EP_DATA(ep);
    route_report(buf, n);
    USB_EP_CTRL(ep) = 1;
}

void route_report(u8 *p, u32 len)
{
    if (len > 1 && p) {
        if (p[0] == 0x5a && p[1] == 0xa5)
            track_output(p, len);
        else if (!p[0] && p[1] == 8 && output_active(p, len))
            return;
    }
    handle_output(p, len);
}

void store_callback(UsbCallback value)
{
    set_report_callback = value;
}

void send_control_chunk(void)
{
    u16 n;
    if (ep_bytes_remaining < EP_CONTROL_SIZE) {
        n = ep_bytes_remaining;
        ep_bytes_remaining = 0;
    } else {
        n = EP_CONTROL_SIZE;
        ep_bytes_remaining -= EP_CONTROL_SIZE;
    }
    ep0_sent = n;
    USB_CTRL_PTR = 0;
    if (n)
        while (n--)
            USB_CTRL_DATA = *ep_src++;
    else
        USB_CTRL_DATA = 0;
}

void get_descriptor(void)
{
    u16 value = setup.value;
    ep_src = 0;
    ep_bytes_remaining = 0;
    switch (value >> 8) {
        case DESC_DEVICE:
            ep_src = get_device();
            ep_bytes_remaining = 18;
            USB_EP_CTRL(5) = 1;
            select_direct();
            break;
        case DESC_CONFIG:
            ep_src = get_configuration();
            ep_bytes_remaining = size_configuration();
            break;
        case DESC_STRING:
            if ((u8)value == 0) {
                ep_src = get_language();
                ep_bytes_remaining = 4;
            } else if ((u8)value == 1) {
                ep_src = get_manufacturer();
                ep_bytes_remaining = size_manufacturer();
            } else if ((u8)value == 2) {
                ep_src = get_serial();
                ep_bytes_remaining = size_serial();
            } else if ((u8)value == 3) {
                ep_src = get_product();
                ep_bytes_remaining = size_product();
            } else if ((u8)value == STRING_OS) {
                ep_src = get_os_string();
                ep_bytes_remaining = size_os_string();
            } else
                request_error = 1;
            break;
        case DESC_QUALIFIER:
            ep_src = get_qualifier();
            ep_bytes_remaining = size_qualifier();
            break;
        default:
            request_error = 1;
    }
    ep_total_len = ep_bytes_remaining;
    if (ep_bytes_remaining > setup.length)
        ep_bytes_remaining = setup.length;
}

void get_hid_descriptor(void)
{
    u8 iface = setup.index;
    switch (setup.value >> 8) {
        case DESC_HID:
            ep_src = interface_descriptor(iface, &ep_bytes_remaining);
            break;
        case DESC_REPORT:
            if (iface < 5)
                ep_src = report_descriptor(iface, &ep_bytes_remaining);
            else
                request_error = 1;
            break;
    }
    if (ep_bytes_remaining > setup.length)
        ep_bytes_remaining = setup.length;
}

void set_hid(int data)
{
    u8 id = setup.value;
    u8 type = setup.value >> 8;
    switch (setup.request) {
        case HID_SET_REPORT:
            switch (type) {
                case 0:
                case 1:
                    break;
                case HID_OUTPUT:
                    if (data) {
                        if (setup.value == 0x200) {
                            if (setup.length == 1)
                                output_byte = USB_CTRL_DATA;
                        } else if (setup.value == 0x205) {
                            u16 length = setup.length;
                            if (set_report_callback)
                                set_report_callback(data, id, length);
                        }
                    }
                    break;
                case HID_FEATURE:
                    if (data) {
                        USB_CTRL_PTR = 0;
                        for (int i = 0; i < 8; i++)
                            feature_bytes[i] = USB_CTRL_DATA;
                    }
                    break;
                default:
                    request_error = 1;
            }
            break;
        case HID_SET_IDLE:
            if (data)
                (void)USB_CTRL_DATA;
            hid_idle_rate = type;
            break;
        case HID_SET_PROTOCOL:
            if (data)
                (void)USB_CTRL_DATA;
            hid_protocol_mode = id;
            USB_EP_CTRL(2) = 0;
            break;
        default:
            request_error = 1;
    }
}

void get_hid(void)
{
    switch (setup.request) {
        case 0:
            USB_CTRL_DATA = 0;
            break;
        case HID_GET_REPORT:
            if (setup.value == 0x305) {
                USB_CTRL_DATA = 4;
                USB_CTRL_DATA = 0x55;
                USB_CTRL_DATA = 0x91;
                USB_CTRL_DATA = 1;
                USB_CTRL_DATA = hid_info[0];
                USB_CTRL_DATA = hid_info[1];
                USB_CTRL_DATA = hid_info[2];
                USB_CTRL_DATA = hid_info[3];
            }
            break;
        case HID_GET_IDLE:
            USB_CTRL_DATA = hid_idle_rate;
            break;
        case HID_GET_PROTOCOL:
            USB_CTRL_DATA = hid_protocol_mode;
            break;
        default:
            request_error = 1;
    }
}

void control_request(u8 data)
{
    u8 type = setup.type;
    u8 code = setup.request;
    u16 n = setup.length;
    USB_CTRL_PTR = 0;
    switch (type) {
        case 0:
            if ((u8)setup.value)
                usb_configured = 1;
            break;
        case 1:
            if (code == USB_SET_INTERFACE)
                break;
            if (code == USB_SET_FEATURE) {
                request_error = 1;
                interface_delay = 1;
            }
            break;
        case 0x21:
            set_hid(data);
            break;
        case 0x22:
        case 0xa2:
            break;
        case 0x80:
            if (code == USB_GET_DESCRIPTOR) {
                if (!data)
                    get_descriptor();
                send_control_chunk();
            }
            break;
        case 0x81:
            if (code == USB_GET_DESCRIPTOR) {
                if (!data)
                    get_hid_descriptor();
                send_control_chunk();
            }
            break;
        case 0xa1:
            get_hid();
            break;
        case 0xc0:
            if (code == 1) {
                if (n != 4)
                    break;
                if (!data) {
                    ep_bytes_remaining = 0;
                    USB_MDEV &= ~8;
                }
                send_control_chunk();
            } else if (code == 0x90) {
                if (n == 16) {
                    if (!data) {
                        ep_src = get_os_header();
                        ep_bytes_remaining = size_os_header();
                    }
                    send_control_chunk();
                } else if (n == 40) {
                    if (!data) {
                        ep_src = get_os_compat();
                        ep_bytes_remaining = size_os_compat();
                        USB_MDEV |= 8;
                    }
                    send_control_chunk();
                }
            }
            break;
        case 0xc1:
            if (code != 1)
                break;
            if (n == 20) {
                if (!data) {
                    ep_src = get_xinput_caps();
                    ep_bytes_remaining = size_xinput_caps();
                }
                send_control_chunk();
            } else if (n == 8) {
                if (!data) {
                    ep_src = get_xinput_zero();
                    ep_bytes_remaining = size_xinput_zero();
                }
                send_control_chunk();
            }
            break;
        default:
            request_error = 1;
    }
}

void usb_setup(void)
{
    USB_SUSPEND_CAL = 0x38;
    USB_CTRL_PTR = 0;
    setup.type = USB_CTRL_DATA;
    setup.request = USB_CTRL_DATA;
    setup.value = usbhw_read_ctrl_ep_u16();
    setup.index = usbhw_read_ctrl_ep_u16();
    setup.length = usbhw_read_ctrl_ep_u16();
    ep_requested = setup.length;
    request_error = 0;
    control_request(0);
    if (request_error)
        USB_CTRL_STATUS = CTRL_DATA_STALL;
    else
        USB_CTRL_STATUS = CTRL_DATA_ACK;
}

void usb_data(void)
{
    USB_SUSPEND_CAL = 0x38;
    USB_CTRL_PTR = 0;
    request_error = 0;
    control_request(1);
    if (request_error)
        USB_CTRL_STATUS = CTRL_DATA_STALL;
    else {
        if (!(ep_total_len & (EP_CONTROL_SIZE - 1)) && !ep0_sent && ep_requested != ep_total_len) {
            USB_SUSPEND_CAL = 0x18;
            USB_CTRL_STATUS = CTRL_DATA_ACK;
        } else
            USB_CTRL_STATUS = CTRL_DATA_ACK;
    }
}

void poll_usb(void)
{
    u8 flags = USB_CTRL_IRQ;
    if (flags & USB_IRQ_SETUP) {
        USB_CTRL_IRQ = USB_IRQ_SETUP;
        usb_setup();
    }
    if (flags & USB_IRQ_DATA) {
        USB_CTRL_IRQ = USB_IRQ_DATA;
        usb_data();
    }
    if (interface_delay == 1) {
        sleep_us(1000);
        interface_delay = 0;
    }
    if (flags & USB_IRQ_STATUS) {
        USB_CTRL_IRQ = USB_IRQ_STATUS;
        USB_SUSPEND_CAL = 0x38;
        if (request_error)
            USB_CTRL_STATUS = CTRL_STATUS_STALL;
        else
            USB_CTRL_STATUS = CTRL_STATUS_ACK;
    }
    flags = USB_IRQ;
    receive_out(flags, 6);
    receive_out(flags, 5);
    if (IRQ_SOURCE & 0x20000) {
        hid_protocol_mode = 1;
        IRQ_SOURCE |= 0x20000;
        for (int i = 0; i < 8; i++) {
            REG8(0x800000 | (0x120 + (i & 7))) = 0;
            endpoint_state[i] = 0;
        }
        USB_EP_CTRL(5) = 1;
        USB_EP_CTRL(6) = 1;
    }
}

void init_usb_irq(void)
{
    usbhw_enable_manual_interrupt(0xa0);
    USB_EP_ENABLE = 0xff;
}

void init_usb_fifo(void)
{
    USB_ISO_MODE &= 0x3f;
    init_usb_irq();
    USB_MDEV &= ~8;
    USB_EP_BUFFER(1) = 0x20;
    USB_EP_BUFFER(2) = 0x40;
    USB_EP_BUFFER(3) = 0x60;
    USB_EP_BUFFER(4) = 0x80;
    USB_EP_BUFFER(5) = 0xc0;
    USB_EP_BUFFER(6) = 0xe0;
}
