/* Main loop of the receiver. */
#include "driver.h"
#include "settings.h"
#include "radio.h"
#include "pairing.h"
#include "link.h"
#include "status.h"
#include "input.h"
#include "feedback.h"
#include "cycle.h"
#include "test_mode.h"
#include "diagnostics.h"
#include "update.h"
#include "usb_device.h"

enum { REPORT_STATS_INTERVAL_US = 1000 * 1000 };

void receiver_cycle(void)
{
    poll_usb();
    service_vendor();
    if (pair_callback) {
        pair_callback(&frame->pairing);
        pair_callback = NULL;
    }
    if (test_mode_active()) {
        process_tone();
    } else {
        check_usb();
        service_link();
        service_input();
        service_radio();
        if (usb_enabled == USB_ACTIVE)
            service_repeat();
        service_motion();
        if (receiver_config.report_stats == REPORT_STATS_RUNNING &&
            clock_time_exceed(report_time, REPORT_STATS_INTERVAL_US)) {
            DiagnosticReport message = {
                {SYNC_FIRST, SYNC_SECOND, CMD_REPORT_STATS, DIAG_SAMPLE, 0, 2, 0xfe}};
            message.usb.received = counter_bytes(report_count);
            message.usb.sent = counter_bytes(sent_total);
            message.usb.busy = counter_bytes(busy_count);
            send_controller(message.bytes, sizeof message);
            busy_count = sent_total = report_count = 0;
            report_time = clock_time();
        }
    }
}
