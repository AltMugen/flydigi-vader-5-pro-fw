/* USB attachment, link timers and report counters. */
#include <string.h>
#include "driver.h"
#include "receiver.h"
#include "scheduler.h"
#include "reports.h"

u16 normal_frames = 0;
UsbStatus previous_usb = USB_INITIAL;
u8 received = 0;

u8 reserved_before_reply[4];
u8 reply_bytes[REPLY_CAPACITY];
UsbStatus usb_enabled;
u8 reserved_after_usb[12];
u16 input_stats[4];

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
    if (link_tick_ready) {
        link_tick_ready = 0;
        schedule_response();
    }
    if (received)
        received = 0;
    if (clock_time_exceed(stats_start_tick, 1000000)) {
        stats_start_tick = clock_time();
        reset_io_stats();
        interval_io_slot_06 = 0;
        link_events = 0;
        rx_valid_total = 0;
        tx_count = 0;
        rx_frame_irqs = 0;
        rx_bad_checksums = 0;
        io_counter_12 = 0;
        fast_slot_count = 0;
        slow_ticks = 0;
    }
    if (pairing_time && clock_time_exceed(pairing_time, settings.pair_timeout_s * 1000000)) {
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
    remaining_repeats = 0;
    reset_channels();
}

static inline int refresh_link(void)
{
    /* service_link clears the frame count once per statistics window. */
    if (!rx_valid_total)
        link_active = 0;
    else
        link_active = 1;
    if (!link_active)
        return 0;

    usb_dp_pullup_en(1);
    link_phase = LINK_MONITOR;
    disconnect_delay = DISCONNECT_TICKS;
    /* The firmware writes link_active again after updating the timer. */
    link_active = 1;
    return 1;
}

void tick_link(void)
{
    if (refresh_link())
        return;
    if (link_phase == LINK_MONITOR) {
        if (disconnect_delay) {
            --disconnect_delay;
            return;
        }
        if (!receiver_config.test_enabled) {
            reset_link();
            usb_dp_pullup_en(0);
        }
    }

    /* The stock handler reads the phase again after reset_link. */
    if (link_phase != LINK_STARTUP)
        return;
    if (!startup_delay) {
        link_phase = LINK_MONITOR;
        if (!link_active && !receiver_config.test_enabled) {
            usb_dp_pullup_en(0);
            link_timeout();
        }
    } else
        --startup_delay;
}

u8 channel_info(ChannelQuery item)
{
    if (item == CHANNEL_INDEX)
        return channel_index;
    if (item == CHANNEL_NUMBER)
        return hop_channels[channel_index];
    return 0;
}

u8 get_rssi(void)
{
    return last_rx_rssi;
}

void count_report(ReportEvent event)
{
    if (event == REPORT_STATS_RESET)
        busy_count = sent_total = report_count = 0;
    else if (event == REPORT_RECEIVED)
        ++report_count;
    else if (event == REPORT_SENT)
        ++sent_total;
    else if (event == REPORT_BUSY)
        ++busy_count;
}
