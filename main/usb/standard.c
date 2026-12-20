#include "control.h"
#include "io.h"
#include <stddef.h>

static union {
    uint16_t word;
    uint8_t bytes[2];
} status;
uint8_t usb_need_zero;

uint8_t *usb_get_configuration(uint16_t size)
{
    if (!size) {
        usb_device->transfer.remaining = 1;
        return NULL;
    }
    usb_requests->get_configuration();
    return &usb_device->configuration;
}

uint8_t *usb_get_interface(uint16_t size)
{
    if (!size) {
        usb_device->transfer.remaining = 1;
        return NULL;
    }
    usb_requests->get_interface();
    return &usb_device->alternate;
}

uint8_t *usb_get_status(uint16_t size)
{
    if (!size) {
        usb_device->transfer.remaining = 2;
        return NULL;
    }

    status.word = 0;
    unsigned recipient = usb_device->request_type & 0x7f;
    if (recipient == USB_DEVICE) {
        if (usb_device->features & USB_REMOTE_WAKEUP)
            status.bytes[0] |= 2;
        if (usb_device->features & USB_SELF_POWERED)
            status.bytes[0] |= 1;
        else
            status.bytes[0] &= ~1;
    } else if (recipient == USB_INTERFACE) {
        return status.bytes;
    } else if (recipient == USB_ENDPOINT) {
        uint8_t index = usb_device->index.low;
        unsigned ep = index & EP_ADDRESS;
        if (index & USB_IN) {
            if ((USB_EP(ep) & EP_TX_STATUS) == EP_TX_STALL)
                status.bytes[0] = 1;
        } else if ((USB_EP(ep) & EP_RX_STATUS) == EP_RX_STALL) {
            status.bytes[0] = 1;
        }
    } else {
        return NULL;
    }
    usb_requests->get_status();
    return status.bytes;
}

static uint8_t send_next(void)
{
    UsbTransfer *transfer = &usb_device->transfer;
    uint16_t size = transfer->remaining;
    uint8_t state = usb_device->state;

    /* A short response ending on a packet boundary needs a zero-length packet. */
    if (size == 0 && state == CONTROL_LAST_IN) {
        if (usb_need_zero == 1) {
            volatile uint32_t *count = packet_field(0, 2);
            *count = 0;
            ep0_tx = EP_TX_VALID;
            usb_need_zero = 0;
        } else {
            ep0_tx = EP_TX_STALL;
            state = CONTROL_STATUS_OUT;
        }
        return state;
    }

    uint16_t packet_size = transfer->packet_size;
    state = size <= packet_size ? CONTROL_LAST_IN : CONTROL_IN;
    size = size < packet_size ? size : packet_size;
    const uint8_t *data = transfer->copy(size);
    usb_pma_write(data, usb_tx_address(0), size);
    usb_tx_count(0, size);
    transfer->remaining -= size;
    transfer->offset += size;
    ep0_tx = EP_TX_VALID;
    ep0_rx = EP_RX_VALID;
    return state;
}

void usb_send_control(void)
{
    uint8_t state = send_next();
    usb_device->state = state;
}

UsbResult usb_set_configuration(void)
{
    if (usb_device->value.low > usb_limits.configurations || usb_device->value.high ||
        usb_device->index.word)
        return USB_UNSUPPORTED;

    usb_device->configuration = usb_device->value.low;
    usb_requests->set_configuration();
    return USB_OK;
}

UsbResult usb_set_interface(void)
{
    UsbResult result =
        usb_properties->check_interface(usb_device->index.low, usb_device->value.low);
    if (!usb_device->configuration || result != USB_OK || usb_device->index.high ||
        usb_device->value.high)
        return USB_UNSUPPORTED;

    usb_requests->set_interface();
    usb_device->interface = usb_device->index.low;
    usb_device->alternate = usb_device->value.low;
    return USB_OK;
}

static inline void set_rx(unsigned ep, uint16_t state)
{
    uint16_t value = USB_EP(ep) & (EP_PRESERVE | EP_RX_STATUS);
    value ^= state;
    USB_EP(ep) = value | EP_DONE;
}

UsbResult usb_clear_feature(void)
{
    unsigned recipient = usb_device->request_type & 0x7f;
    if (recipient == USB_DEVICE) {
        usb_device->features &= ~USB_REMOTE_WAKEUP;
        return USB_OK;
    } else if (recipient == USB_ENDPOINT) {
        if (usb_device->value.word || usb_device->index.high)
            return USB_UNSUPPORTED;

        uint8_t index = usb_device->index.low;
        unsigned ep = index & ~USB_IN;
        uint16_t state = (index & USB_IN) ? USB_EP(ep) & EP_TX_STATUS : USB_EP(ep) & EP_RX_STATUS;
        if (ep >= usb_limits.endpoints || !state || !usb_device->configuration)
            return USB_UNSUPPORTED;

        if (index & USB_IN) {
            if ((USB_EP(ep) & EP_TX_STATUS) == EP_TX_STALL) {
                usb_clear_tx_toggle(ep);
                usb_tx_status(ep, EP_TX_VALID);
            }
        } else if ((USB_EP(ep) & EP_RX_STATUS) == EP_RX_STALL) {
            if (ep == 0)
                usb_rx_count(0, hid_properties.packet_size);
            else
                usb_clear_rx_toggle(ep);
            set_rx(ep, EP_RX_VALID);
        }
        usb_requests->clear_feature();
        return USB_OK;
    }
    return USB_UNSUPPORTED;
}

UsbResult usb_set_endpoint_feature(void)
{
    uint8_t index = usb_device->index.low;
    unsigned ep = index & ~USB_IN;
    uint16_t state = (index & USB_IN) ? USB_EP(ep) & EP_TX_STATUS : USB_EP(ep) & EP_RX_STATUS;
    if (ep >= usb_limits.endpoints || usb_device->value.word || !state ||
        !usb_device->configuration)
        return USB_UNSUPPORTED;

    if (index & USB_IN) {
        uint16_t value = USB_EP(ep) & (EP_PRESERVE | EP_TX_STATUS);
        value ^= EP_TX_STALL;
        USB_EP(ep) = value | EP_DONE;
    } else {
        set_rx(ep, EP_RX_STALL);
    }
    usb_requests->set_endpoint_feature();
    return USB_OK;
}

uint8_t *usb_descriptor(uint16_t size, const UsbDescriptor *descriptor)
{
    uint16_t offset = usb_device->transfer.offset;
    if (!size) {
        usb_device->transfer.remaining = descriptor->size - offset;
        return NULL;
    }
    return (uint8_t *)descriptor->data + offset;
}
