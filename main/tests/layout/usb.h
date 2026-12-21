#include "usb/control.h"

static inline void layout_usb(void)
{
    OFFSET(UsbControl, device);
    OFFSET(UsbControl, ep0_rx);
    OFFSET(UsbControl, ep0_tx);
    OFFSET(UsbControl, need_zero);
    OFFSET(UsbDevice, features);
    OFFSET(UsbDevice, index.low);
    OFFSET(UsbDevice, length);
    OFFSET(UsbDevice, request_type);
    OFFSET(UsbDevice, state);
    OFFSET(UsbDevice, transfer);
    OFFSET(UsbDevice, transfer.offset);
    OFFSET(UsbDevice, transfer.remaining);
    OFFSET(UsbDevice, value.high);
    OFFSET(UsbDevice, value.low);
    OFFSET(UsbTransfer, offset);
}
