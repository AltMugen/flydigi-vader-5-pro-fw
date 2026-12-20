#include "usb/control.h"

static inline void layout_usb(void)
{
    OFFSET(UsbControl, device);
    OFFSET(UsbControl, ep0_rx);
    OFFSET(UsbControl, ep0_tx);
    OFFSET(UsbControl, need_zero);
}
