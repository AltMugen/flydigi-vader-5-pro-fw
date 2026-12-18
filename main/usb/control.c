#include "control.h"
#include "io.h"

UsbDevice *usb_device;
UsbProperties *usb_properties;
uint16_t usb_interrupt_mask;
static UsbDevice device;
UsbRequests *usb_requests;

void usb_address(uint8_t address)
{
    for (uint8_t ep = 0; ep < usb_limits.endpoints; ++ep)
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
