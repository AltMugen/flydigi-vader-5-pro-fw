/* USB attachment, link timers and report counters. */
#include <string.h>
#include "driver.h"
#include "receiver.h"
#include "scheduler.h"
#include "reports.h"

UsbStatus usb_enabled;
static UsbStatus previous_usb;
u16 report_count, sent_total, busy_count;
u32 report_time;
u8 received;
static u8 link_active;
static volatile u8 link_tick_ready;
static LinkPhase link_phase = LINK_STARTUP;
static u16 startup_delay = STARTUP_TICKS;
static u16 disconnect_delay;
u16 link_events, rx_valid_total, tx_count, rx_frame_irqs, rx_bad_checksums;
u16 io_counter_12;
static u16 fast_slot_count, slow_ticks;
static u32 stats_start_tick;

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

/* The receiver leaves the bus while no controller is linked. An update
 * started in the startup window must not lose the bus halfway. */
static inline void detach_usb(void)
{
    if (!update_running())
        usb_dp_pullup_en(0);
}

static inline int refresh_link(void)
{
    /* service_link clears the frame count once per statistics window. */
    link_active = rx_valid_total != 0;
    if (!link_active)
        return 0;

    usb_dp_pullup_en(1);
    link_phase = LINK_MONITOR;
    disconnect_delay = DISCONNECT_TICKS;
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
            detach_usb();
        }
    }

    if (link_phase != LINK_STARTUP)
        return;
    if (!startup_delay) {
        link_phase = LINK_MONITOR;
        if (!link_active && !receiver_config.test_enabled)
            detach_usb();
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

_attribute_ram_code_sec_ void timer_tick(void)
{
    tick_link();
    tick_input();
    if (!pairing) {
        if (hold_ticks)
            --hold_ticks;
        if (link_established) {
            tick_connected();
            if (timer_period == 500)
                ++fast_slot_count;
            else
                ++slow_ticks;
            link_tick_ready = 1;
        }
    }
}
