#include "driver.h"
#include "receiver.h"
#include "scheduler.h"
#include "test_mode.h"

volatile int idle_time_ms = 0;
u32 smoothed_rssi = 0, report_time = 0;
u8 data_frame_seen = 0;

u32 image_file_size = 0;
VendorFrame usb_ep0_rx_buffer = {{0}};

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
        if (receiver_config.report_stats == REPORT_STATS_RUNNING && clock_time_exceed(report_time, 1000000)) {
            DiagnosticReport message = {{SYNC_FIRST, SYNC_SECOND, CMD_REPORT_STATS, DIAG_SAMPLE, 0, 2, 0xfe}};
            message.usb.received.low = report_count;
            message.usb.received.high = report_count >> 8;
            message.usb.sent.low = sent_total;
            message.usb.sent.high = sent_total >> 8;
            message.usb.busy.low = busy_count;
            message.usb.busy.high = busy_count >> 8;
            send_controller(message.bytes, sizeof message);
            busy_count = sent_total = report_count = 0;
            report_time = clock_time();
        }
    }
}
