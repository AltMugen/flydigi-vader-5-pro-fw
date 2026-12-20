#include "usb/transfer.h"
#include "usb/control.h"
#include "usb/device.h"
#include "usb/io.h"
#include <stdbool.h>

static uint8_t usb_endpoint;

uint16_t usb_transfer_irq(void)
{
    uint16_t irq;
    while ((irq = USB_STATUS) & USB_TRANSFER) {
        /* Scan the endpoint registers in order. IN wins if both sides completed.
         * The controller's own direction flag stands when no register reports a
         * packet. */
        bool out = irq & USB_DIRECTION;
        for (unsigned i = 0; i < 8; ++i) {
            uint32_t ep = USB_EP(i);
            if (ep & EP_DONE) {
                usb_endpoint = i;
                if (ep & EP_RX_DONE)
                    out = true;
                if (ep & EP_TX_DONE)
                    out = false;
                break;
            }
        }

        if (usb_endpoint == 0) {
            if (usb_control_packet(out))
                return irq;
        } else {
            uint16_t status = USB_EP(usb_endpoint);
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
    return irq;
}
