#include <string.h>
#include "driver.h"
#include "receiver.h"
#include "scheduler.h"
#include "reports.h"
#include "usb_endpoint.h"

/* Report lengths and flags shared with the USB service loop. */
u8 ef_ready = 0, dirty_groups = 0, raw_size = 0;
u8 channel_samples = 0;
UsbStatus last_host_status = USB_INITIAL;
u8 repeat_length = 0, special_packet_ready = 0;
volatile ReplyKind sent_kind = REPLY_NONE;

u8 reserved_after_stats[36];
RepeatBuffer repeat_data;
OutputBuffer output_data;
u8 reserved_after_output_data[10];

_attribute_ram_code_sec_ int send_controller(const u8 *src, u8 n)
{
    return write_endpoint(EP_CONTROLLER, src, n);
}

_attribute_ram_code_sec_ int send_ep2(const u8 *src, u8 n)
{
    return write_endpoint(EP_DESKTOP, src, n);
}
