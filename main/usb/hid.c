#include "usb/hid.h"
#include "usb/descriptors.h"
#include "usb/device.h"
#include "usb/io.h"
#include "usb/power.h"
#include "usb/reports.h"
#include <stdbool.h>
#include <stddef.h>

/* How far the host has brought the device up. The values are the factory
 * image's. */
typedef enum { USB_DETACHED = 0, USB_ATTACHED = 1, USB_ADDRESSED = 4, USB_CONFIGURED = 5 } UsbState;

/* Set on a bus reset and when the host assigns an address or a configuration.
 * The firmware does not read it. */
static volatile UsbState usb_state;

void hid_set_configuration(void)
{
    if (usb_device->configuration)
        usb_state = USB_CONFIGURED;
}

void hid_set_address(void)
{
    usb_state = USB_ADDRESSED;
}

void hid_status_out(void) {}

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
        copy = hid_report_request(request);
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
    usb_state = USB_DETACHED;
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
    usb_state = USB_ATTACHED;
}
