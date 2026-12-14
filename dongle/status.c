/* USB attachment, link timers and report counters. */
#include <string.h>
#include "driver.h"
#include "receiver.h"
#include "scheduler.h"

u8 reserved_before_reply[4];
u8 reply_bytes[REPLY_CAPACITY];
u8 usb_enabled;
u8 reserved_after_usb[12];
u16 input_stats[4];

void setup_usb(void)
{
    init_usb_fifo();
    store_callback(usb_callback);
    reg_usb_ep_en = BIT(EP_XINPUT) | BIT(EP_DESKTOP) | BIT(EP_CONTROLLER) | BIT(EP_VENDOR) |
                    BIT(EP_XINPUT_OUT) | BIT(EP_CONTROLLER_OUT);
    reset_usb_queue();
    gpio_set_func(GPIO_DP, DP);
    gpio_set_func(GPIO_DM, DM);
    gpio_set_input_en(GPIO_DP | GPIO_DM, 1);
    usb_dp_pullup_en(1);
    init_input_state();
}

void init_io_receiver(void)
{
    setup_radio();
    reset_motion();
    setup_usb();
    pm_set_suspend_power_cfg(2, 1);
    irq_enable();
}

void service_link(void)
{
    if (timed_out) {
        timed_out = 0;
        schedule_response();
    }
    if (received)
        received = 0;
    if (clock_time_exceed(stats_time, 1000000)) {
        stats_time = clock_time();
        usb_count = 0;
        events = 0;
        for (int i = 0; i < 4; i++)
            input_stats[i] = 0;
        timeouts = 0;
        links = 0;
        rx_frames = 0;
        tx_count = 0;
        rx_count = 0;
        rx_bad_checksums = 0;
        errors = 0;
        fast_ticks = 0;
        slow_ticks = 0;
    }
    if (pairing_time && clock_time_exceed(pairing_time, settings.timeout * 1000000)) {
        pairing_time = 0;
        pairing = 0;
        pair_state = 0;
    }
}

void check_usb(void)
{
    if (reg_usb_host_conn & BIT(7)) {
        if (reg_irq_src & FLD_IRQ_USB_PWDN_EN) {
            if (reg_usb_mdev & BIT(2))
                usb_enabled = USB_POWER_DOWN_MDEV2;
            else
                usb_enabled = USB_POWER_DOWN;
        } else
            usb_enabled = USB_ACTIVE;
    } else
        usb_enabled = USB_DETACHED;
    if (previous_usb != usb_enabled) {
        previous_usb = usb_enabled;
        usb_changed(usb_enabled);
    }
}

void reset_link(void)
{
    init_queues();
    repeat_count = 0;
    reset_channels();
}

void tick_link(void)
{
    if (!rx_frames)
        link_active = 0;
    else
        link_active = 1;
    if (link_active) {
        usb_dp_pullup_en(1);
        link_phase = 1;
        disconnect_delay = 2000;
        link_active = 1;
        return;
    }
    /* Phase zero has its own startup timer below. */
    switch (link_phase) {
        case 1:
            if (disconnect_delay) {
                --disconnect_delay;
                return;
            }
            if (!receiver_config.test_enabled) {
                reset_link();
                usb_dp_pullup_en(0);
            }
            break;
    }
    if (!link_phase) {
        if (!startup_delay) {
            link_phase = 1;
            if (!link_active && !receiver_config.test_enabled) {
                usb_dp_pullup_en(0);
                link_timeout();
            }
        } else
            --startup_delay;
    }
}

u8 channel_info(u8 item)
{
    if (item == 1)
        return channel_index;
    if (item == 2)
        return hop_channels[channel_index];
    return 0;
}

u8 get_rssi(void)
{
    return rssi;
}

void count_report(u8 event)
{
    if (event == REPORT_STATS_RESET)
        busy_count = sent_count = report_count = 0;
    else if (event == REPORT_RECEIVED)
        ++report_count;
    else if (event == REPORT_SENT)
        ++sent_count;
    else if (event == REPORT_BUSY)
        ++busy_count;
}
