#include "usb/hid.h"
#include "usb/descriptors.h"
#include "usb/device.h"
#include "usb/features.h"
#include "usb/io.h"
#include "usb/power.h"
#include "usb/reports.h"
#include <stdbool.h>
#include <stddef.h>

enum { DETACHED = 0, ATTACHED = 1, ADDRESSED = 4, CONFIGURED = 5 };

void hid_set_configuration(void)
{
    if (usb_device->configuration)
        usb_state = CONFIGURED;
}

void hid_set_address(void)
{
    usb_state = ADDRESSED;
}

void hid_status_out(void) {}

/* The control code reads a length of 0xffff as a deferred request and then
 * answers no further SETUP packet, so a host could lock endpoint 0 with one
 * request. No report is longer than the buffer it is exchanged through. */
static bool fits_buffer(void)
{
    return usb_device->length <= sizeof hid_report_buffer;
}

UsbResult hid_data_setup(uint8_t request)
{
    UsbCopy copy = NULL;
    uint8_t target = recipient();
    if (request == USB_GET_DESCRIPTOR && target == USB_INTERFACE) {
        if (usb_device->value.high == REPORT_DESCRIPTOR)
            copy = hid_get_report_descriptor;
        else if (usb_device->value.high == HID_DESCRIPTOR)
            copy = hid_get_descriptor;
    } else if (target == (USB_CLASS | USB_INTERFACE)) {
        switch (request) {
            case GET_REPORT: {
                uint8_t id = usb_device->value.low;
                if (id >= 1 && id <= 3 && fits_buffer()) {
                    uint8_t index = 2 * id - 1;
                    hid_features[index](hid_report_buffer + 1);
                    copy = hid_get_report;
                }
                break;
            }
            case SET_REPORT: {
                /* A report shorter than its descriptor says would leave the
                 * handler reading what the previous report left behind. */
                uint8_t id = usb_device->value.low;
                if (id >= 1 && id <= 5 && fits_buffer() &&
                    usb_device->length > hid_report_sizes[id - 1]) {
                    hid_pending_request = SET_REPORT;
                    copy = hid_set_report;
                }
                break;
            }
            default:
                break;
        }
    }
    if (!copy)
        return USB_UNSUPPORTED;
    usb_device->transfer.copy = copy;
    usb_device->transfer.offset = 0;
    copy(0);
    return USB_OK;
}

UsbResult hid_no_data_setup(uint8_t request)
{
    return USB_UNSUPPORTED;
}

UsbResult hid_check_interface(uint8_t interface, uint8_t alternate)
{
    if (alternate)
        return USB_UNSUPPORTED;
    return interface ? USB_UNSUPPORTED : USB_OK;
}

void hid_init(void)
{
    usb_read_serial();
    usb_device->configuration = 0;
    usb_power_on();
    usb_enable_interrupts();
    usb_state = DETACHED;
}

void hid_reset(void)
{
    usb_device->configuration = 0;
    usb_device->features = config_descriptor[7];
    usb_set_table(0);
    usb_set_type(0, EP_CONTROL);
    usb_tx_status(0, EP_TX_NAK);
    usb_set_rx_address(0, 96);
    usb_rx_count(0, hid_properties.packet_size);
    usb_set_tx_address(0, 32);
    usb_clear_kind(0);
    usb_rx_valid(0);
    usb_address(0);
    usb_state = ATTACHED;
}
