#include "driver.h"
#include "receiver.h"
#include "scheduler.h"
#include "test_mode.h"

void receiver_cycle(void)
{
    poll_usb();
    service_vendor();
    if (pair_callback) {
        pair_callback(frame);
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
            u8 message[REPORT_SIZE] = {SYNC_FIRST, SYNC_SECOND, CMD_REPORT_STATS, 1, 0, 2, 0xfe};
            message[7] = report_count;
            message[8] = report_count >> 8;
            message[9] = sent_count;
            message[10] = sent_count >> 8;
            message[11] = busy_count;
            message[12] = busy_count >> 8;
            send_controller(message, sizeof message);
            busy_count = sent_count = report_count = 0;
            report_time = clock_time();
        }
    }
}
