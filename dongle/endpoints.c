#include <string.h>
#include "driver.h"
#include "receiver.h"
#include "usb_endpoint.h"

u16 window_events;

_attribute_ram_code_sec_ int send_controller(const u8 *src, u8 n)
{
    return write_endpoint(EP_CONTROLLER, src, n);
}

_attribute_ram_code_sec_ int send_ep2(const u8 *src, u8 n)
{
    return write_endpoint(EP_DESKTOP, src, n);
}
