#include "usb/standard.h"
#include "usb/descriptors.h"
#include "usb/io.h"
#include <stdbool.h>
#include <stddef.h>

/* The data of GET_STATUS, GET_CONFIGURATION or GET_INTERFACE, from the call
 * that supplies it until the control code has put it into packet memory. */
static union {
    uint16_t word;
    uint8_t bytes[2];
} reply;

uint8_t *usb_get_configuration(uint16_t size)
{
    if (!size) {
        usb_set_length(1);
        return NULL;
    }
    hid_requests.get_configuration();
    reply.bytes[0] = usb_device()->configuration;
    return reply.bytes;
}

uint8_t *usb_get_interface(uint16_t size)
{
    if (!size) {
        usb_set_length(1);
        return NULL;
    }
    hid_requests.get_interface();
    reply.bytes[0] = usb_device()->alternate;
    return reply.bytes;
}

uint8_t *usb_get_status(uint16_t size)
{
    const UsbDevice *device = usb_device();
    if (!size) {
        usb_set_length(2);
        return NULL;
    }

    reply.word = 0;
    unsigned target = recipient();
    if (target == USB_DEVICE) {
        if (device->features & USB_REMOTE_WAKEUP)
            reply.bytes[0] |= 2;
        if (device->features & USB_SELF_POWERED)
            reply.bytes[0] |= 1;
        else
            reply.bytes[0] &= ~1;
    } else if (target == USB_INTERFACE) {
        return reply.bytes;
    } else if (target == USB_ENDPOINT) {
        uint8_t index = device->index.low;
        unsigned ep = index & EP_ADDRESS;
        bool in = index & USB_IN;
        if (endpoint_status(ep, in) == (in ? EP_TX_STALL : EP_RX_STALL))
            reply.bytes[0] = 1;
    } else {
        return NULL;
    }
    hid_requests.get_status();
    return reply.bytes;
}

UsbResult usb_set_configuration(void)
{
    const UsbDevice *device = usb_device();
    if (device->value.low > usb_limits.configurations || device->value.high || device->index.word)
        return USB_UNSUPPORTED;

    usb_configure(device->value.low);
    hid_requests.set_configuration();
    return USB_OK;
}

UsbResult usb_set_interface(void)
{
    const UsbDevice *device = usb_device();
    UsbResult result = hid_properties.check_interface(device->index.low, device->value.low);
    if (!device->configuration || result != USB_OK || device->index.high || device->value.high)
        return USB_UNSUPPORTED;

    hid_requests.set_interface();
    usb_select_interface(device->index.low, device->value.low);
    return USB_OK;
}

UsbResult usb_clear_feature(void)
{
    const UsbDevice *device = usb_device();
    unsigned target = recipient();
    if (target == USB_DEVICE) {
        usb_set_features(device->features & ~USB_REMOTE_WAKEUP);
        return USB_OK;
    }
    if (target == USB_ENDPOINT) {
        if (device->value.word || device->index.high)
            return USB_UNSUPPORTED;

        uint8_t index = device->index.low;
        unsigned ep = index & ~USB_IN;
        uint16_t state = endpoint_status(ep, index & USB_IN);
        if (ep >= usb_limits.endpoints || !state || !device->configuration)
            return USB_UNSUPPORTED;

        if (index & USB_IN) {
            if (endpoint_status(ep, true) == EP_TX_STALL) {
                usb_clear_tx_toggle(ep);
                set_ep_status(ep, EP_TX_STATUS, EP_TX_VALID);
            }
        } else if (endpoint_status(ep, false) == EP_RX_STALL) {
            if (ep == 0)
                usb_rx_count(0, hid_properties.packet_size);
            else
                usb_clear_rx_toggle(ep);
            set_ep_status(ep, EP_RX_STATUS, EP_RX_VALID);
        }
        hid_requests.clear_feature();
        return USB_OK;
    }
    return USB_UNSUPPORTED;
}

UsbResult usb_set_endpoint_feature(void)
{
    const UsbDevice *device = usb_device();
    uint8_t index = device->index.low;
    unsigned ep = index & ~USB_IN;
    uint16_t state = endpoint_status(ep, index & USB_IN);
    if (ep >= usb_limits.endpoints || device->value.word || !state || !device->configuration)
        return USB_UNSUPPORTED;

    if (index & USB_IN)
        set_ep_status(ep, EP_TX_STATUS, EP_TX_STALL);
    else
        set_ep_status(ep, EP_RX_STATUS, EP_RX_STALL);
    hid_requests.set_endpoint_feature();
    return USB_OK;
}

uint8_t *usb_descriptor(uint16_t size, const UsbDescriptor *descriptor)
{
    uint16_t offset = usb_device()->transfer.offset;
    if (!size) {
        usb_set_length(descriptor->size - offset);
        return NULL;
    }
    return (uint8_t *)descriptor->data + offset;
}
