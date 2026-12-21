/* USB attachment, link timers and report counters. */
#include <string.h>
#include "driver.h"
#include "settings.h"
#include "radio.h"
#include "pairing.h"
#include "channels.h"
#include "link.h"
#include "status.h"
#include "input.h"
#include "feedback.h"
#include "output.h"
#include "scheduler.h"
#include "update.h"
#include "usb_device.h"

typedef enum { LINK_STARTUP, LINK_MONITOR } LinkPhase;
enum { STARTUP_TICKS = 60000, DISCONNECT_TICKS = 2000, RATE_WINDOW_US = 1000 * 1000 };

UsbStatus usb_enabled;
static UsbStatus previous_usb;
u16 report_count, sent_total, busy_count;
u32 report_time;
static u8 link_active;
static volatile u8 link_tick_ready;
static LinkPhase link_phase = LINK_STARTUP;
static u16 startup_delay = STARTUP_TICKS;
static u16 disconnect_delay;
/* Frames accepted in the current one-second window. */
u16 rx_valid_total;
static u32 window_start_tick;

void init_io_receiver(void)
{
    setup_radio();
    reset_motion();
    setup_usb();
    pm_set_suspend_power_cfg(PM_POWER_USB, 1);
    irq_enable();
}

void service_link(void)
{
    if (link_tick_ready) {
        link_tick_ready = 0;
        schedule_response();
    }
    if (clock_time_exceed(window_start_tick, RATE_WINDOW_US)) {
        window_start_tick = clock_time();
        rx_valid_total = 0;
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

static void reset_link(void)
{
    init_queues();
    reset_feedback();
    reset_output();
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
    /* service_link clears the frame count once per second. */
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
    if (!pairing && link_established) {
        tick_connected();
        link_tick_ready = 1;
    }
}
