/* USB setup packets, control transfers and endpoint initialization. */
#include "driver.h"
#include "app.h"
#include "usb_descriptors.h"
#include "usb_config.h"
#ifdef F5_CONTROLLER
#include "main_mcu.h"
#endif

/* Feature report ID 5 appends these bytes after 04 55 91 01. */
static u8 hid_info[4];

u8 host_keyboard_status;
u8 host_cmd[EP_CONTROL_SIZE];
u8 edp_toggle[8];

enum {
    USB_IN = 0x80,
    USB_CLASS = 0x20,
    USB_VENDOR = 0x40,
    USB_DEVICE = 0,
    USB_INTERFACE = 1,
    USB_ENDPOINT = 2
};

enum {
    USB_GET_DESCRIPTOR = 6,
    USB_SET_FEATURE = 3,
    USB_SET_INTERFACE = 11,
    HID_GET_REPORT = 1,
    HID_GET_IDLE = 2,
    HID_GET_PROTOCOL = 3,
    HID_SET_REPORT = 9,
    HID_SET_IDLE = 10,
    HID_SET_PROTOCOL = 11,
    HID_INPUT = 1,
    HID_OUTPUT = 2,
    HID_FEATURE = 3
};

typedef struct {
    u8 type, request;
    u16 value, index, length;
} Setup;

STATIC_ASSERT(setup_size, sizeof(Setup) == EP_CONTROL_SIZE);

static u8 hid_idle_rate;
static UsbCallback set_report_callback;
static u16 ep_requested;
static u8 set_feature_delay_pending;
static u8 hid_protocol_mode;
static u16 ep0_sent;
static Setup setup;
static u16 ep_bytes_remaining;
static int request_error;
static const u8 *ep_src;
static u16 ep_total_len;

#ifdef F5_CONTROLLER
void route_report(u8 *p, u32 len)
{
    if (len > 1 && p) {
        if (p[0] == SYNC_FIRST && p[1] == SYNC_SECOND)
            track_output(p, len);
        else if (!p[0] && p[1] == XINPUT_OUTPUT_SIZE && output_active())
            return;
    }
    handle_output(p, len);
}
#endif

static inline void receive_out(unsigned flags, int ep)
{
    const int bit = 1 << ep;
    if (!(flags & bit))
        return;
    u8 buf[USB_OUT_BUFFER_SIZE];
    usbhw_clr_eps_irq(bit);
    u8 n = reg_usb_ep_ptr(ep);
    usbhw_reset_ep_ptr(ep);
    /* Drop a packet longer than any report this interface defines. */
    if (n <= sizeof buf) {
        for (u8 i = 0; i < n; i++)
            buf[i] = usbhw_read_ep_data(ep);
#ifdef F5_CONTROLLER
        route_report(buf, n);
#else
        handle_output(buf, n);
#endif
    }
    usbhw_data_ep_ack(ep);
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
    if (n) {
        while (n--)
            usbhw_write_ctrl_ep_data(*ep_src++);
    } else
        usbhw_write_ctrl_ep_data(0);
}

void get_descriptor(void)
{
    u16 value = setup.value;
    ep_src = NULL;
    ep_bytes_remaining = 0;
    switch (value >> 8) {
        case DESC_DEVICE:
            ep_src = get_device();
            ep_bytes_remaining = sizeof(struct device_id);
            usbhw_data_ep_ack(EP_XINPUT_OUT);
#ifdef F5_CONTROLLER
            select_direct();
#endif
            break;
        case DESC_CONFIG:
            ep_src = get_configuration();
            ep_bytes_remaining = size_configuration();
            break;
        case DESC_STRING:
            if ((u8)value == STRING_LANGUAGE) {
                ep_src = get_language();
                ep_bytes_remaining = 4;
            } else if ((u8)value == STRING_MANUFACTURER) {
                ep_src = get_manufacturer();
                ep_bytes_remaining = size_manufacturer();
            } else if ((u8)value == STRING_PRODUCT) {
                ep_src = get_product();
                ep_bytes_remaining = size_product();
            } else if ((u8)value == STRING_SERIAL) {
                ep_src = get_serial();
                ep_bytes_remaining = size_serial();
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
            /* Stock also accepts index 4 and returns the vendor report. */
            if (iface <= INTERFACE_COUNT)
                ep_src = report_descriptor(iface, &ep_bytes_remaining);
            else
                request_error = 1;
            break;
        default:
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
                case HID_INPUT:
                    break;
                case HID_OUTPUT:
                    if (data) {
                        if (setup.value == (HID_OUTPUT << 8)) {
                            if (setup.length == 1)
                                host_keyboard_status = usbhw_read_ctrl_ep_data();
                        } else if (setup.value == ((HID_OUTPUT << 8) | VENDOR_REPORT_ID)) {
                            u16 length = setup.length;
                            if (set_report_callback)
                                set_report_callback(data, id, length);
                        }
                    }
                    break;
                case HID_FEATURE:
                    if (data) {
                        usbhw_reset_ctrl_ep_ptr();
                        for (size_t i = 0; i < sizeof host_cmd; i++)
                            host_cmd[i] = usbhw_read_ctrl_ep_data();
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
            reg_usb_ep_ctrl(EP_DESKTOP) = 0;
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
            if (setup.value == ((HID_FEATURE << 8) | VENDOR_REPORT_ID)) {
                usbhw_write_ctrl_ep_data(4);
                usbhw_write_ctrl_ep_data(0x55);
                usbhw_write_ctrl_ep_data(0x91);
                usbhw_write_ctrl_ep_data(1);
                for (size_t i = 0; i < sizeof hid_info; i++)
                    usbhw_write_ctrl_ep_data(hid_info[i]);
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
        case USB_DEVICE:
            break;
        case USB_INTERFACE:
            if (code == USB_SET_INTERFACE)
                break;
            if (code == USB_SET_FEATURE) {
                request_error = 1;
                set_feature_delay_pending = 1;
            }
            break;
        case USB_CLASS | USB_INTERFACE:
            set_hid(data);
            break;
        case USB_CLASS | USB_ENDPOINT:
        case USB_IN | USB_CLASS | USB_ENDPOINT:
            break;
        case USB_IN | USB_DEVICE:
            if (code == USB_GET_DESCRIPTOR) {
                if (!data)
                    get_descriptor();
                send_control_chunk();
            }
            break;
        case USB_IN | USB_INTERFACE:
            if (code == USB_GET_DESCRIPTOR) {
                if (!data)
                    get_hid_descriptor();
                send_control_chunk();
            }
            break;
        case USB_IN | USB_CLASS | USB_INTERFACE:
            get_hid();
            break;
        case USB_IN | USB_VENDOR | USB_DEVICE:
            if (code == 1) {
                if (n != 4)
                    break;
                if (!data) {
                    ep_bytes_remaining = 0;
                    reg_usb_mdev &= ~BIT(3);
                }
                send_control_chunk();
            } else if (code == OS_VENDOR_CODE) {
                if (n == OS_HEADER_SIZE) {
                    if (!data) {
                        ep_src = get_os_header();
                        ep_bytes_remaining = size_os_header();
                    }
                    send_control_chunk();
                } else if (n == OS_COMPAT_SIZE) {
                    if (!data) {
                        ep_src = get_os_compat();
                        ep_bytes_remaining = size_os_compat();
                        reg_usb_mdev |= BIT(3);
                    }
                    send_control_chunk();
                }
            }
            break;
        case USB_IN | USB_VENDOR | USB_INTERFACE:
            if (code != 1)
                break;
            if (n == XINPUT_SIZE) {
                if (!data) {
                    ep_src = get_xinput_caps();
                    ep_bytes_remaining = size_xinput_caps();
                }
                send_control_chunk();
            } else if (n == XINPUT_OUTPUT_SIZE) {
                if (!data) {
                    ep_src = get_xinput_output_caps();
                    ep_bytes_remaining = size_xinput_output_caps();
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
    else if (!(ep_total_len & (EP_CONTROL_SIZE - 1)) && !ep0_sent && ep_requested != ep_total_len) {
        reg_usb_sups_cyc_cali = 0x18;
        usbhw_write_ctrl_ep_ctrl(FLD_EP_DAT_ACK);
    } else
        usbhw_write_ctrl_ep_ctrl(FLD_EP_DAT_ACK);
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
    if (set_feature_delay_pending == 1) {
        /* The B80 USB demo delays SET_FEATURE for the Chapter 8 test. */
        sleep_us(1000);
        set_feature_delay_pending = 0;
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
    /* Preserve the order when both OUT endpoints have pending data. */
#ifdef F5_CONTROLLER
    receive_out(flags, EP_CONTROLLER_OUT);
    receive_out(flags, EP_XINPUT_OUT);
#else
    receive_out(flags, EP_XINPUT_OUT);
    receive_out(flags, EP_CONTROLLER_OUT);
#endif
    if (reg_irq_src & FLD_IRQ_USB_RST_EN) {
        hid_protocol_mode = 1;
        reg_irq_src |= FLD_IRQ_USB_RST_EN;
        for (size_t i = 0; i < sizeof edp_toggle; i++) {
            reg_usb_ep_ctrl(i) = 0;
            edp_toggle[i] = 0;
        }
        usbhw_data_ep_ack(EP_XINPUT_OUT);
        usbhw_data_ep_ack(EP_CONTROLLER_OUT);
#ifdef F5_CONTROLLER
        reset_gamepad_delivery();
#endif
    }
}

void init_usb_irq(void)
{
    usbhw_enable_manual_interrupt(FLD_CTRL_EP_AUTO_STD | FLD_CTRL_EP_AUTO_DESC);
    reg_usb_ep_en = 0xff;
}

void init_usb_fifo(void)
{
    reg_usb_iso_mode &= 0x3f;
    init_usb_irq();
    reg_usb_mdev &= ~BIT(3);
    reg_usb_ep_buf_addr(EP_XINPUT) = 0x20;
    reg_usb_ep_buf_addr(EP_DESKTOP) = 0x40;
    reg_usb_ep_buf_addr(EP_CONTROLLER) = 0x60;
    reg_usb_ep_buf_addr(EP_VENDOR) = 0x80;
    reg_usb_ep_buf_addr(EP_XINPUT_OUT) = 0xc0;
    reg_usb_ep_buf_addr(EP_CONTROLLER_OUT) = 0xe0;
}
