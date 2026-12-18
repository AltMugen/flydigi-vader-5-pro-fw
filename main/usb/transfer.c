#include "control.h"
#include "io.h"

volatile uint16_t ep0_rx, ep0_tx;
uint8_t usb_endpoint;

UsbCallback usb_in_handlers[7] = {
    usb_noop, usb_noop, usb_noop, usb_noop, usb_noop, usb_noop, usb_noop
};
UsbCallback usb_out_handlers[7] = {
    usb_noop, usb_noop, usb_noop, usb_noop, usb_noop, usb_noop, usb_noop
};

static inline void acknowledge_in(uint8_t ep)
{
    USB_EP(ep) = USB_EP(ep) & (EP_PRESERVE & ~EP_TX_DONE);
}

static inline void acknowledge_out(uint8_t ep)
{
    USB_EP(ep) = USB_EP(ep) & (EP_PRESERVE & ~EP_RX_DONE);
}

/* The controller toggles STAT bits written as ones. Both directions
 * must be updated together before we leave the control endpoint. */
static inline void restore_control(void)
{
    uint32_t value = USB_EP(0) & (EP_PRESERVE | EP_TX_STATUS | EP_RX_STATUS);
    if (ep0_rx & 0x1000)
        value ^= 0x1000;
    if (ep0_rx & 0x2000)
        value ^= 0x2000;
    if (ep0_tx & 0x10)
        value ^= 0x10;
    if (ep0_tx & 0x20)
        value ^= 0x20;
    USB_EP(0) = (uint16_t)(value | EP_DONE);
}

void usb_transfer_irq(void)
{
    volatile uint16_t status = 0;
    while ((usb_irq = USB_STATUS) & USB_TRANSFER) {
        /* Scan the endpoint registers in order. IN wins if both sides completed. */
        for (unsigned i = 0; i < 8; ++i) {
            uint32_t ep = USB_EP(i);
            if (ep & EP_DONE) {
                usb_endpoint = i;
                if (ep & EP_RX_DONE)
                    usb_irq |= USB_DIRECTION;
                if (ep & EP_TX_DONE)
                    usb_irq &= ~USB_DIRECTION;
                break;
            }
        }

        if (usb_endpoint == 0) {
            ep0_rx = USB_EP(0);
            ep0_tx = ep0_rx & EP_TX_STATUS;
            ep0_rx &= EP_RX_STATUS;
            uint32_t value = USB_EP(0) & (EP_PRESERVE | EP_TX_STATUS | EP_RX_STATUS);
            USB_EP(0) = (value ^ (EP_RX_NAK | EP_TX_NAK)) | EP_DONE;
            if (!(usb_irq & USB_DIRECTION)) {
                acknowledge_in(0);
                usb_control_in();
                restore_control();
                return;
            }
            status = USB_EP(0);
            if (status & EP_SETUP) {
                acknowledge_out(0);
                usb_control_setup();
                restore_control();
                return;
            }
            if (status & EP_RX_DONE) {
                acknowledge_out(0);
                usb_control_out();
                restore_control();
                return;
            }
        } else {
            status = USB_EP(usb_endpoint);
            if (status & EP_RX_DONE) {
                acknowledge_out(usb_endpoint);
                usb_out_handlers[usb_endpoint - 1]();
            }
            if (status & EP_TX_DONE) {
                acknowledge_in(usb_endpoint);
                usb_in_handlers[usb_endpoint - 1]();
            }
        }
    }
}
