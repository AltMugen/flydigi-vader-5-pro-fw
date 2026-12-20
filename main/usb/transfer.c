#include "usb/transfer.h"
#include "usb/control.h"
#include "usb/device.h"
#include "usb/io.h"
#include <stdbool.h>

volatile uint16_t ep0_rx, ep0_tx;
static uint8_t usb_endpoint;

static inline void acknowledge_in(uint8_t ep)
{
    USB_EP(ep) = USB_EP(ep) & (EP_PRESERVE & ~EP_TX_DONE);
}

static inline void acknowledge_out(uint8_t ep)
{
    USB_EP(ep) = USB_EP(ep) & (EP_PRESERVE & ~EP_RX_DONE);
}

/* Both directions must be updated together before we leave the control
 * endpoint. */
static inline void restore_control(void)
{
    uint16_t rx = ep0_rx & EP_RX_STATUS;
    uint16_t tx = ep0_tx & EP_TX_STATUS;
    set_ep_status(0, EP_RX_STATUS | EP_TX_STATUS, rx | tx);
}

void usb_transfer_irq(void)
{
    while ((usb_irq = USB_STATUS) & USB_TRANSFER) {
        /* Scan the endpoint registers in order. IN wins if both sides completed.
         * The controller's own direction flag stands when no register reports a
         * packet. */
        bool out = usb_irq & USB_DIRECTION;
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
            ep0_rx = USB_EP(0);
            ep0_tx = ep0_rx & EP_TX_STATUS;
            ep0_rx &= EP_RX_STATUS;
            set_ep_status(0, EP_RX_STATUS | EP_TX_STATUS, EP_RX_NAK | EP_TX_NAK);
            if (!out) {
                acknowledge_in(0);
                usb_control_in();
                restore_control();
                return;
            }
            uint16_t status = USB_EP(0);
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
}
