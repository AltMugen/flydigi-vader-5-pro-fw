#include "control.h"
#include "io.h"
#include <stdbool.h>
#include <stddef.h>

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

static bool valid_address(void)
{
    if (usb_device->value.low > 127)
        return false;
    if (usb_device->value.high || usb_device->index.word || usb_device->configuration)
        return false;
    return true;
}

static uint32_t no_data_request(void)
{
    UsbResult result = USB_UNSUPPORTED;
    uint8_t request = usb_device->request;
    uint8_t recipient = usb_device->request_type & 0x7f;
    if (recipient == USB_DEVICE) {
        switch (request) {
            case USB_SET_CONFIGURATION:
                result = usb_set_configuration();
                break;
            case USB_SET_ADDRESS:
                if (!valid_address())
                    return CONTROL_STALLED;
                result = USB_OK;
                break;
            case USB_SET_FEATURE:
                if (usb_device->value.low == 1 && !usb_device->index.word) {
                    usb_device->features |= USB_REMOTE_WAKEUP;
                    usb_requests->set_device_feature();
                    result = USB_OK;
                }
                break;
            case USB_CLEAR_FEATURE:
                if (usb_device->value.low == 1 && !usb_device->index.word &&
                    (usb_device->features & USB_REMOTE_WAKEUP))
                    result = usb_clear_feature();
                break;
            default:
                break;
        }
    } else if (recipient == USB_INTERFACE) {
        if (request == USB_SET_INTERFACE)
            result = usb_set_interface();
    } else if (recipient == USB_ENDPOINT) {
        if (request == USB_CLEAR_FEATURE)
            result = usb_clear_feature();
        else if (request == USB_SET_FEATURE)
            result = usb_set_endpoint_feature();
    }

    if (result != USB_OK) {
        result = usb_properties->no_data_setup(request);
        if (result == USB_NOT_READY)
            return CONTROL_PAUSED;
        if (result != USB_OK)
            return CONTROL_STALLED;
    }

    uint32_t *count = (uint32_t *)packet_field(0, 2);
    *count = 0;
    ep0_tx = EP_TX_VALID;
    return CONTROL_STATUS_IN;
}

static UsbCopy device_status(void)
{
    if (usb_device->index.word)
        return NULL;
    return usb_get_status;
}

static void data_request(void)
{
    enum { DEVICE_DESCRIPTOR = 1, CONFIG_DESCRIPTOR = 2, STRING_DESCRIPTOR = 3 };
    UsbResult result = USB_OK;
    UsbCopy copy = NULL;
    uint8_t request = usb_device->request;

    if (request == USB_GET_DESCRIPTOR) {
        if ((usb_device->request_type & 0x7f) == USB_DEVICE) {
            if (usb_device->value.high == DEVICE_DESCRIPTOR)
                copy = usb_properties->device;
            else if (usb_device->value.high == CONFIG_DESCRIPTOR)
                copy = usb_properties->config;
            else if (usb_device->value.high == STRING_DESCRIPTOR)
                copy = usb_properties->string;
        }
    } else if (request == USB_GET_STATUS && !usb_device->value.word && !usb_device->index.high &&
               usb_device->length == 2) {
        uint8_t recipient = usb_device->request_type & 0x7f;
        if (recipient == USB_DEVICE) {
            copy = device_status();
        } else if (recipient == USB_INTERFACE) {
            if (usb_properties->check_interface(usb_device->index.low, 0) == USB_OK &&
                usb_device->configuration)
                copy = usb_get_status;
        } else if (recipient == USB_ENDPOINT) {
            uint8_t index = usb_device->index.low;
            unsigned ep = index & EP_ADDRESS;
            uint16_t state =
                (index & USB_IN) ? USB_EP(ep) & EP_TX_STATUS : USB_EP(ep) & EP_RX_STATUS;
            if (ep < usb_limits.endpoints && !(index & 0x70) && state)
                copy = usb_get_status;
        }
    } else if (request == USB_GET_CONFIGURATION) {
        if ((usb_device->request_type & 0x7f) == USB_DEVICE)
            copy = usb_get_configuration;
    } else if (request == USB_GET_INTERFACE) {
        if ((usb_device->request_type & 0x7f) == USB_INTERFACE && usb_device->configuration &&
            !usb_device->value.word && !usb_device->index.high && usb_device->length == 1 &&
            usb_properties->check_interface(usb_device->index.low, 0) == USB_OK)
            copy = usb_get_interface;
    }

    if (copy) {
        usb_device->transfer.copy = copy;
        usb_device->transfer.offset = 0;
        copy(0);
    } else {
        result = usb_properties->data_setup(usb_device->request);
        if (result == USB_NOT_READY) {
            usb_device->state = CONTROL_PAUSED;
            return;
        }
    }

    /* The class driver can defer a request by leaving the length at 0xffff. */
    UsbTransfer *transfer = &usb_device->transfer;
    if (transfer->remaining == UINT16_MAX) {
        usb_device->state = CONTROL_PAUSED;
        return;
    }
    if (result == USB_UNSUPPORTED) {
        usb_device->state = CONTROL_STALLED;
        return;
    }
    if (!transfer->remaining) {
        usb_device->state = CONTROL_STALLED;
        return;
    }

    if (usb_device->request_type & USB_IN) {
        volatile uint32_t requested = usb_device->length;
        if (transfer->remaining > requested) {
            transfer->remaining = requested;
        } else if (transfer->remaining < usb_device->length) {
            if (transfer->remaining < usb_properties->packet_size)
                usb_need_zero = 0;
            else if (transfer->remaining % usb_properties->packet_size == 0)
                usb_need_zero = 1;
        }
        transfer->packet_size = usb_properties->packet_size;
        usb_send_control();
    } else {
        usb_device->state = CONTROL_OUT;
        ep0_rx = EP_RX_VALID;
    }
}

uint8_t usb_control_setup(void)
{
    const uint16_t *address = (const uint16_t *)packet_field(0, 4);
    if (usb_device->state != CONTROL_PAUSED) {
        /* Each pair of bytes occupies the low half of a PMA bus word. */
        const uint8_t *setup = (const uint8_t *)(USB_PMA + 2 * *address);
        usb_device->request_type = setup[0];
        usb_device->request = setup[1];
        usb_device->value.word = usb_swap16(*(const uint16_t *)(setup + 4));
        usb_device->index.word = usb_swap16(*(const uint16_t *)(setup + 8));
        usb_device->length = *(const uint16_t *)(setup + 12);
    }
    usb_device->state = CONTROL_SETTING_UP;
    if (!usb_device->length)
        usb_device->state = no_data_request();
    else
        data_request();
    return finish_transfer();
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
    /* The first and the last arm both stall. The order of the tests stays as
     * it is so that the update path keeps its listing. */
    // NOLINTNEXTLINE(bugprone-branch-clone)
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

void usb_noop(void) {}

void usb_init(void)
{
    usb_device = &device;
    usb_device->state = CONTROL_IN;
    usb_properties = &hid_properties;
    usb_requests = &hid_requests;
    usb_properties->init();
}
