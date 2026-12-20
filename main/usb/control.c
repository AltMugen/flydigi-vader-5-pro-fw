#include "usb/control.h"
#include "usb/descriptors.h"
#include "usb/io.h"
#include "usb/standard.h"
#include <stdbool.h>
#include <stddef.h>

UsbDevice *usb_device;
static UsbControl control;

/* Arms endpoint 0 to send a packet without data: the status stage of a request
 * that carries data to the device or none, or the end of a short response. */
static void send_zero_length(void)
{
    usb_tx_count(0, 0);
    control.ep0_tx = EP_TX_VALID;
}

/* Says whether the class driver deferred the request. */
static bool finish_transfer(void)
{
    usb_rx_count(0, hid_properties.packet_size);
    if (usb_device->state == CONTROL_STALLED) {
        control.ep0_rx = EP_RX_STALL;
        control.ep0_tx = EP_TX_STALL;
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

static UsbResult device_request(void)
{
    /* The one feature of a device that a host can set or clear. */
    bool remote_wakeup = usb_device->value.low == 1 && !usb_device->index.word;

    switch (usb_device->request) {
        case USB_SET_CONFIGURATION:
            return usb_set_configuration();
        case USB_SET_ADDRESS:
            return valid_address() ? USB_OK : USB_ERROR_REQUEST;
        case USB_SET_FEATURE:
            if (!remote_wakeup)
                return USB_UNSUPPORTED;
            usb_device->features |= USB_REMOTE_WAKEUP;
            hid_requests.set_device_feature();
            return USB_OK;
        case USB_CLEAR_FEATURE:
            if (!remote_wakeup || !(usb_device->features & USB_REMOTE_WAKEUP))
                return USB_UNSUPPORTED;
            return usb_clear_feature();
        default:
            return USB_UNSUPPORTED;
    }
}

/* Carries out a standard request without data. USB_UNSUPPORTED leaves the
 * request to the class driver. */
static UsbResult standard_request(void)
{
    uint8_t request = usb_device->request;
    switch (recipient()) {
        case USB_DEVICE:
            return device_request();
        case USB_INTERFACE:
            return request == USB_SET_INTERFACE ? usb_set_interface() : USB_UNSUPPORTED;
        case USB_ENDPOINT:
            if (request == USB_CLEAR_FEATURE)
                return usb_clear_feature();
            if (request == USB_SET_FEATURE)
                return usb_set_endpoint_feature();
            return USB_UNSUPPORTED;
        default:
            return USB_UNSUPPORTED;
    }
}

static ControlState no_data_request(void)
{
    UsbResult result = standard_request();
    if (result == USB_UNSUPPORTED)
        result = hid_properties.no_data_setup(usb_device->request);
    if (result == USB_NOT_READY)
        return CONTROL_PAUSED;
    if (result != USB_OK)
        return CONTROL_STALLED;

    send_zero_length();
    return CONTROL_STATUS_IN;
}

static ControlState send_next(void)
{
    UsbTransfer *transfer = &usb_device->transfer;
    uint16_t size = transfer->remaining;
    ControlState state = usb_device->state;

    /* A short response ending on a packet boundary needs a zero-length packet. */
    if (size == 0 && state == CONTROL_LAST_IN) {
        if (control.need_zero) {
            send_zero_length();
            control.need_zero = false;
        } else {
            control.ep0_tx = EP_TX_STALL;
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
    control.ep0_tx = EP_TX_VALID;
    control.ep0_rx = EP_RX_VALID;
    return state;
}

void usb_send_control(void)
{
    usb_device->state = send_next();
}

/* GET_STATUS answers for the device, for the one interface once the device is
 * configured, and for an endpoint direction that is enabled. */
static UsbCopy status_source(void)
{
    switch (recipient()) {
        case USB_DEVICE:
            return usb_device->index.word ? NULL : usb_get_status;
        case USB_INTERFACE:
            if (hid_properties.check_interface(usb_device->index.low, 0) == USB_OK &&
                usb_device->configuration)
                return usb_get_status;
            return NULL;
        case USB_ENDPOINT: {
            uint8_t index = usb_device->index.low;
            unsigned ep = index & EP_ADDRESS;
            uint16_t state = endpoint_status(ep, index & USB_IN);
            if (ep < usb_limits.endpoints && !(index & 0x70) && state)
                return usb_get_status;
            return NULL;
        }
        default:
            return NULL;
    }
}

/* The routine that supplies the data of a standard request, or NULL when the
 * request is not one of them or is malformed. The class driver gets the
 * request then. */
static UsbCopy standard_source(void)
{
    enum { DEVICE_DESCRIPTOR = 1, CONFIG_DESCRIPTOR = 2, STRING_DESCRIPTOR = 3 };

    switch (usb_device->request) {
        case USB_GET_DESCRIPTOR:
            if (recipient() != USB_DEVICE)
                return NULL;
            switch (usb_device->value.high) {
                case DEVICE_DESCRIPTOR:
                    return hid_properties.device;
                case CONFIG_DESCRIPTOR:
                    return hid_properties.config;
                case STRING_DESCRIPTOR:
                    return hid_properties.string;
                default:
                    return NULL;
            }
        case USB_GET_STATUS:
            if (usb_device->value.word || usb_device->index.high || usb_device->length != 2)
                return NULL;
            return status_source();
        case USB_GET_CONFIGURATION:
            return recipient() == USB_DEVICE ? usb_get_configuration : NULL;
        case USB_GET_INTERFACE:
            if (recipient() == USB_INTERFACE && usb_device->configuration &&
                !usb_device->value.word && !usb_device->index.high && usb_device->length == 1 &&
                hid_properties.check_interface(usb_device->index.low, 0) == USB_OK)
                return usb_get_interface;
            return NULL;
        default:
            return NULL;
    }
}

/* Starts the data stage once the length of the response or of the expected
 * data is in transfer.remaining. */
static void start_data_stage(void)
{
    UsbTransfer *transfer = &usb_device->transfer;
    if (usb_device->request_type & USB_IN) {
        uint16_t requested = usb_device->length;
        if (transfer->remaining > requested) {
            transfer->remaining = requested;
        } else if (transfer->remaining < requested) {
            if (transfer->remaining < hid_properties.packet_size)
                control.need_zero = false;
            else if (transfer->remaining % hid_properties.packet_size == 0)
                control.need_zero = true;
        }
        transfer->packet_size = hid_properties.packet_size;
        usb_send_control();
    } else {
        usb_device->state = CONTROL_OUT;
        control.ep0_rx = EP_RX_VALID;
    }
}

static void data_request(void)
{
    UsbResult result = USB_OK;
    UsbCopy copy = standard_source();
    if (copy) {
        usb_start_copy(copy);
    } else {
        result = hid_properties.data_setup(usb_device->request);
        if (result == USB_NOT_READY) {
            usb_device->state = CONTROL_PAUSED;
            return;
        }
    }

    /* The class driver can defer a request by leaving the length at 0xffff. */
    if (usb_device->transfer.remaining == UINT16_MAX) {
        usb_device->state = CONTROL_PAUSED;
        return;
    }
    if (result == USB_UNSUPPORTED || !usb_device->transfer.remaining) {
        usb_device->state = CONTROL_STALLED;
        return;
    }
    start_data_stage();
}

bool usb_control_setup(void)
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

bool usb_control_in(void)
{
    ControlState state = usb_device->state;
    if (state == CONTROL_IN || state == CONTROL_LAST_IN) {
        usb_send_control();
        state = usb_device->state;
    } else if (state == CONTROL_STATUS_IN) {
        /* SET_ADDRESS takes effect after the host acknowledges the status packet. */
        if (usb_device->request == USB_SET_ADDRESS && recipient() == USB_DEVICE) {
            usb_address(usb_device->value.low);
            hid_requests.set_address();
        }
        hid_properties.status_in();
        control.ep0_rx = EP_RX_NAK;
        control.ep0_tx = EP_TX_STALL;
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
        control.ep0_rx = EP_RX_VALID;
        send_zero_length();
    }

    if (transfer->remaining >= transfer->packet_size) {
        usb_device->state = CONTROL_OUT;
    } else if (transfer->remaining) {
        usb_device->state = CONTROL_LAST_OUT;
    } else {
        usb_device->state = CONTROL_STATUS_IN;
        send_zero_length();
    }
}

bool usb_control_out(void)
{
    ControlState state = usb_device->state;
    /* The first and the last arm both stall. The order of the tests stays as
     * it is so that the update path keeps its listing. */
    // NOLINTNEXTLINE(bugprone-branch-clone)
    if (state == CONTROL_IN || state == CONTROL_LAST_IN) {
        state = CONTROL_STALLED;
    } else if (state == CONTROL_STATUS_OUT) {
        hid_properties.status_out();
        control.ep0_rx = EP_RX_NAK;
        control.ep0_tx = EP_TX_STALL;
    } else if (state == CONTROL_LAST_OUT || state == CONTROL_OUT) {
        receive_control();
        state = usb_device->state;
    } else {
        state = CONTROL_STALLED;
    }
    usb_device->state = state;
    return finish_transfer();
}

/* Both directions must be updated together before we leave the control
 * endpoint. */
static inline void restore_control(void)
{
    uint16_t rx = control.ep0_rx & EP_RX_STATUS;
    uint16_t tx = control.ep0_tx & EP_TX_STATUS;
    set_ep_status(0, EP_RX_STATUS | EP_TX_STATUS, rx | tx);
}

bool usb_control_packet(bool out)
{
    control.ep0_rx = USB_EP(0);
    control.ep0_tx = control.ep0_rx & EP_TX_STATUS;
    control.ep0_rx &= EP_RX_STATUS;
    set_ep_status(0, EP_RX_STATUS | EP_TX_STATUS, EP_RX_NAK | EP_TX_NAK);

    if (!out) {
        acknowledge_in(0);
        usb_control_in();
    } else {
        uint16_t status = USB_EP(0);
        if (status & EP_SETUP) {
            acknowledge_out(0);
            usb_control_setup();
        } else if (status & EP_RX_DONE) {
            acknowledge_out(0);
            usb_control_out();
        } else {
            return false;
        }
    }
    restore_control();
    return true;
}

void usb_address(uint8_t address)
{
    int count = usb_limits.endpoints;
    for (int ep = 0; ep < count; ++ep)
        USB_EP(ep) = (USB_EP(ep) & EP_ATTRIBUTES) | ep | EP_DONE;
    USB_ADDRESS = address | USB_ENABLED;
}

void usb_start_copy(UsbCopy copy)
{
    control.device.transfer.copy = copy;
    control.device.transfer.offset = 0;
    copy(0);
}

void usb_set_length(uint16_t length)
{
    control.device.transfer.remaining = length;
}

void usb_configure(uint8_t configuration)
{
    control.device.configuration = configuration;
}

void usb_select_interface(uint8_t interface, uint8_t alternate)
{
    control.device.interface = interface;
    control.device.alternate = alternate;
}

void usb_set_features(uint8_t features)
{
    control.device.features = features;
}

void usb_noop(void) {}

void usb_init(void)
{
    usb_device = &control.device;
    usb_device->state = CONTROL_IN;
    hid_properties.init();
}
