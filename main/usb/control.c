#include "control.h"
#include "io.h"

UsbDevice *usb_device;
UsbProperties *usb_properties;
uint16_t usb_interrupt_mask;
static UsbDevice device;
UsbRequests *usb_requests;

static uint8_t finish_transfer(void)
{
    usb_rx_count(0, hid_properties.packet_size);
    if (usb_device->state == CONTROL_STALLED) {
        ep0_rx = EP_RX_STALL;
        ep0_tx = EP_TX_STALL;
    }
    return usb_device->state == CONTROL_PAUSED;
}

uint8_t usb_control_in(void)
{
    uint32_t state = usb_device->state;
    if (state == CONTROL_IN || state == CONTROL_LAST_IN) {
        usb_send_control();
        state = usb_device->state;
    } else if (state == CONTROL_STATUS_IN) {
        /* SET_ADDRESS takes effect after the host acknowledges the status packet. */
        if (usb_device->request == USB_SET_ADDRESS &&
            (usb_device->request_type & 0x7f) == USB_DEVICE) {
            usb_address(usb_device->value.low);
            usb_requests->set_address();
        }
        usb_properties->status_in();
        ep0_rx = EP_RX_NAK;
        ep0_tx = EP_TX_STALL;
        state = CONTROL_STATUS_IN;
    } else {
        state = CONTROL_STALLED;
    }
    usb_device->state = state;
    return finish_transfer();
}

static void receive_control(void)
{
    UsbTransfer *transfer = &usb_device->transfer;
    if (transfer->copy && transfer->remaining) {
        uint16_t size = transfer->remaining;
        if (size > transfer->packet_size)
            size = transfer->packet_size;
        uint8_t *dest = transfer->copy(size);
        transfer->remaining -= size;
        transfer->offset += size;
        usb_pma_read(dest, usb_rx_address(0), size);
    }

    if (transfer->remaining != 0) {
        ep0_rx = EP_RX_VALID;
        usb_tx_count(0, 0);
        ep0_tx = EP_TX_VALID;
    }

    if (transfer->remaining >= transfer->packet_size) {
        usb_device->state = CONTROL_OUT;
    } else if (transfer->remaining) {
        usb_device->state = CONTROL_LAST_OUT;
    } else {
        usb_device->state = CONTROL_STATUS_IN;
        uint32_t *count = (uint32_t *)packet_field(0, 2);
        *count = 0;
        ep0_tx = EP_TX_VALID;
    }
}

uint8_t usb_control_out(void)
{
    uint8_t state = usb_device->state;
    if (state == CONTROL_IN || state == CONTROL_LAST_IN) {
        state = CONTROL_STALLED;
    } else if (state == CONTROL_STATUS_OUT) {
        usb_properties->status_out();
        ep0_rx = EP_RX_NAK;
        ep0_tx = EP_TX_STALL;
    } else if (state == CONTROL_LAST_OUT || state == CONTROL_OUT) {
        receive_control();
        state = usb_device->state;
    } else {
        state = CONTROL_STALLED;
    }
    usb_device->state = state;
    return finish_transfer();
}

void usb_address(uint8_t address)
{
    int count = usb_limits.endpoints;
    for (int ep = 0; ep < count; ++ep)
        USB_EP(ep) = (USB_EP(ep) & EP_ATTRIBUTES) | ep | EP_DONE;
    USB_ADDRESS = address | USB_ENABLED;
}

void usb_noop(void)
{
}

void usb_init(void)
{
    usb_device = &device;
    usb_device->state = CONTROL_IN;
    usb_properties = &hid_properties;
    usb_requests = &hid_requests;
    usb_properties->init();
}
