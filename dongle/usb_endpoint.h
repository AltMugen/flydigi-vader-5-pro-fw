#ifndef RECEIVER_USB_ENDPOINT_H
#define RECEIVER_USB_ENDPOINT_H

#include "driver.h"

/* A disconnected or powered-down endpoint counts as a completed transfer. */
static inline int write_endpoint(unsigned ep, const u8 *src, u8 n)
{
    if (reg_irq_src & FLD_IRQ_USB_PWDN_EN) {
        reg_usb_ep_ctrl(ep) = 0;
        return 1;
    }
    if (!reg_usb_host_conn) {
        reg_usb_ep_ctrl(ep) = 0;
        return 1;
    }
    if (usbhw_is_ep_busy(ep))
        return 0;
    usbhw_reset_ep_ptr(ep);
    for (u8 i = 0; i < n; i++)
        usbhw_write_ep_data(ep, src[i]);
    usbhw_data_ep_ack(ep);
    return 1;
}

#endif
