#include <string.h>
#include "driver.h"
#include "app.h"
#include "usb_endpoint.h"

_attribute_ram_code_sec_ int send_xinput(const u8 *src, u8 n)
{
    if (reg_irq_src & FLD_IRQ_USB_PWDN_EN) {
        reg_usb_ep_ctrl(EP_XINPUT) = 0;
    } else if (!reg_usb_host_conn) {
        reg_usb_ep_ctrl(EP_XINPUT) = 0;
    } else {
        if (usbhw_is_ep_busy(EP_XINPUT))
            return 0;
        usbhw_reset_ep_ptr(EP_XINPUT);
        for (int i = 0; i < n; i++)
            usbhw_write_ep_data(EP_XINPUT, src[i]);
        usbhw_data_ep_ack(EP_XINPUT);
    }
    return 1;
}

_attribute_ram_code_sec_ int send_controller(const u8 *src, u8 n)
{
    return write_endpoint(EP_CONTROLLER, src, n);
}

_attribute_ram_code_sec_ int send_ep2(const u8 *src, u8 n)
{
    return write_endpoint(EP_DESKTOP, src, n);
}
