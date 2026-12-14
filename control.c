/* USB setup packets, control transfers and endpoint initialization. */
#include "driver.h"
#include "app.h"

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
    HID_FEATURE = 3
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
    u8 buf[REPORT_SIZE];
    usbhw_clr_eps_irq(bit);
    u8 n = reg_usb_ep_ptr(ep);
    usbhw_reset_ep_ptr(ep);
    for (u8 i = 0; i < n; i++)
        buf[i] = usbhw_read_ep_data(ep);
    route_report(buf, n);
    usbhw_data_ep_ack(ep);
}

void route_report(u8 *p, u32 len)
{
    if (len > 1 && p) {
        if (p[0] == SYNC_FIRST && p[1] == SYNC_SECOND)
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
    usbhw_reset_ctrl_ep_ptr();
    if (n)
        while (n--)
            usbhw_write_ctrl_ep_data(*ep_src++);
    else
        usbhw_write_ctrl_ep_data(0);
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
            usbhw_data_ep_ack(5);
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
                                output_byte = usbhw_read_ctrl_ep_data();
                        } else if (setup.value == 0x205) {
                            u16 length = setup.length;
                            if (set_report_callback)
                                set_report_callback(data, id, length);
                        }
                    }
                    break;
                case HID_FEATURE:
                    if (data) {
                        usbhw_reset_ctrl_ep_ptr();
                        for (int i = 0; i < 8; i++)
                            feature_bytes[i] = usbhw_read_ctrl_ep_data();
                    }
                    break;
                default:
                    request_error = 1;
            }
            break;
        case HID_SET_IDLE:
            if (data)
                (void)usbhw_read_ctrl_ep_data();
            hid_idle_rate = type;
            break;
        case HID_SET_PROTOCOL:
            if (data)
                (void)usbhw_read_ctrl_ep_data();
            hid_protocol_mode = id;
            reg_usb_ep_ctrl(2) = 0;
            break;
        default:
            request_error = 1;
    }
}

void get_hid(void)
{
    switch (setup.request) {
        case 0:
            usbhw_write_ctrl_ep_data(0);
            break;
        case HID_GET_REPORT:
            if (setup.value == 0x305) {
                usbhw_write_ctrl_ep_data(4);
                usbhw_write_ctrl_ep_data(0x55);
                usbhw_write_ctrl_ep_data(0x91);
                usbhw_write_ctrl_ep_data(1);
                usbhw_write_ctrl_ep_data(hid_info[0]);
                usbhw_write_ctrl_ep_data(hid_info[1]);
                usbhw_write_ctrl_ep_data(hid_info[2]);
                usbhw_write_ctrl_ep_data(hid_info[3]);
            }
            break;
        case HID_GET_IDLE:
            usbhw_write_ctrl_ep_data(hid_idle_rate);
            break;
        case HID_GET_PROTOCOL:
            usbhw_write_ctrl_ep_data(hid_protocol_mode);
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
    usbhw_reset_ctrl_ep_ptr();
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
                    reg_usb_mdev &= ~8;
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
                        reg_usb_mdev |= 8;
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
    reg_usb_sups_cyc_cali = 0x38;
    usbhw_reset_ctrl_ep_ptr();
    setup.type = usbhw_read_ctrl_ep_data();
    setup.request = usbhw_read_ctrl_ep_data();
    setup.value = usbhw_read_ctrl_ep_u16();
    setup.index = usbhw_read_ctrl_ep_u16();
    setup.length = usbhw_read_ctrl_ep_u16();
    ep_requested = setup.length;
    request_error = 0;
    control_request(0);
    if (request_error)
        usbhw_write_ctrl_ep_ctrl(FLD_EP_DAT_STALL);
    else
        usbhw_write_ctrl_ep_ctrl(FLD_EP_DAT_ACK);
}

void usb_data(void)
{
    reg_usb_sups_cyc_cali = 0x38;
    usbhw_reset_ctrl_ep_ptr();
    request_error = 0;
    control_request(1);
    if (request_error)
        usbhw_write_ctrl_ep_ctrl(FLD_EP_DAT_STALL);
    else {
        if (!(ep_total_len & (EP_CONTROL_SIZE - 1)) && !ep0_sent && ep_requested != ep_total_len) {
            reg_usb_sups_cyc_cali = 0x18;
            usbhw_write_ctrl_ep_ctrl(FLD_EP_DAT_ACK);
        } else
            usbhw_write_ctrl_ep_ctrl(FLD_EP_DAT_ACK);
    }
}

void poll_usb(void)
{
    unsigned flags = usbhw_get_ctrl_ep_irq();
    if (flags & FLD_CTRL_EP_IRQ_SETUP) {
        usbhw_clr_ctrl_ep_irq(FLD_CTRL_EP_IRQ_SETUP);
        usb_setup();
    }
    if (flags & FLD_CTRL_EP_IRQ_DATA) {
        usbhw_clr_ctrl_ep_irq(FLD_CTRL_EP_IRQ_DATA);
        usb_data();
    }
    if (interface_delay == 1) {
        sleep_us(1000);
        interface_delay = 0;
    }
    if (flags & FLD_CTRL_EP_IRQ_STA) {
        usbhw_clr_ctrl_ep_irq(FLD_CTRL_EP_IRQ_STA);
        reg_usb_sups_cyc_cali = 0x38;
        if (request_error)
            usbhw_write_ctrl_ep_ctrl(FLD_EP_STA_STALL);
        else
            usbhw_write_ctrl_ep_ctrl(FLD_EP_STA_ACK);
    }
    flags = usbhw_get_eps_irq();
    receive_out(flags, 6);
    receive_out(flags, 5);
    if (reg_irq_src & FLD_IRQ_USB_RST_EN) {
        hid_protocol_mode = 1;
        reg_irq_src |= FLD_IRQ_USB_RST_EN;
        for (int i = 0; i < 8; i++) {
            reg_usb_ep_ctrl(i) = 0;
            endpoint_state[i] = 0;
        }
        usbhw_data_ep_ack(5);
        usbhw_data_ep_ack(6);
    }
}

void init_usb_irq(void)
{
    usbhw_enable_manual_interrupt(0xa0);
    reg_usb_ep_en = 0xff;
}

void init_usb_fifo(void)
{
    reg_usb_iso_mode &= 0x3f;
    init_usb_irq();
    reg_usb_mdev &= ~8;
    reg_usb_ep_buf_addr(1) = 0x20;
    reg_usb_ep_buf_addr(2) = 0x40;
    reg_usb_ep_buf_addr(3) = 0x60;
    reg_usb_ep_buf_addr(4) = 0x80;
    reg_usb_ep_buf_addr(5) = 0xc0;
    reg_usb_ep_buf_addr(6) = 0xe0;
}
