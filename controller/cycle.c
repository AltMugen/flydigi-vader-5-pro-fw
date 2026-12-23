/* Main loop. The 16 MHz timer also drives periodic status reports. */
#include <string.h>
#include "driver.h"
#include "cycle.h"
#include "link.h"
#include "channels.h"
#include "radio.h"
#include "host.h"
#include "main_mcu.h"
#include "reports.h"
#include "usb_device.h"
#include "update.h"
#include "diagnostics.h"
#include "test_mode.h"
#include "pins.h"

/* Constants for the EE/F0 link report sent over UART. */
enum { TRANSPORT_USB = 1, TRANSPORT_RADIO = 2 };
enum { PEER_UNSYNCED, PEER_SYNCED, PEER_UNAVAILABLE };
typedef enum { STATUS_UNSET, STATUS_UNSYNCED, STATUS_PAIRING, STATUS_SYNCED } ConnectionStatus;

enum {
    NOTIFY_INTERVAL_US = 500 * 1000,
    WAKE_DEBOUNCE_US = 10 * 1000,
    /* Packet counts and channel statistics are both sampled once a second. */
    SAMPLE_INTERVAL_US = 1000 * 1000
};

u32 system_notify_time, sample_start;
u8 link_status_reports, startup_pending;
static u32 channel_stats_tick;
static ConnectionStatus last_connection_status = STATUS_UNSET;
/* A change of mode triggers an EE/F0 report. */
static ControllerMode previous_mode = MODE_RADIO;

void restart_packet_counts(ControllerCountState next)
{
    const u8 cmd[REPORT_SIZE] = PACKET_COUNT_RESET;
    if (queue_command(&radio_command_queue, cmd, REPORT_SIZE) == QUEUE_COMMAND_QUEUED) {
        app_config.packet_counts = next;
        packet_counter.sent = 0;
        packet_counter.received = 0;
        sample_start = clock_time();
    }
}

static void send_link_status(void)
{
    Report msg = {{SYNC_FIRST, SYNC_SECOND, CMD_INPUT, INPUT_LINK_STATUS}};
    if (app_config.mode == MODE_USB) {
        msg.link.transport = TRANSPORT_USB;
        msg.link.peer = PEER_UNAVAILABLE;
    } else {
        msg.link.transport = TRANSPORT_RADIO;
        if (radio_link_state < LINK_PAIRED) {
            msg.link.peer = PEER_UNAVAILABLE;
            last_connection_status = STATUS_PAIRING;
        } else if (!peer_synced) {
            msg.link.peer = PEER_UNSYNCED;
            last_connection_status = STATUS_UNSYNCED;
        } else {
            msg.link.peer = PEER_SYNCED;
            last_connection_status = STATUS_SYNCED;
        }
    }
    msg.link.version_lo = RF_VERSION_LO;
    msg.link.version_hi = RF_VERSION_HI;
    msg.checksum = report_checksum(msg.bytes);
    uart_reply(msg.bytes);
    app_config.notify = 0;
}

static inline void notify_controller(void)
{
    if (startup_pending) {
        if (!clock_time_exceed(system_notify_time, NOTIFY_INTERVAL_US))
            return;
        system_notify_time = clock_time();
        app_config.notify = 1;
        if (!link_status_reports || !--link_status_reports)
            startup_pending = 0;
    }

    int mode_changed = 0;
    if (app_config.forget_peer) {
        clear_receiver_id();
        drop_link();
        radio_link_state = LINK_PAIRING;
        app_config.forget_peer = 0;
        app_config.notify = 1;
    } else if (app_config.mode != previous_mode) {
        mode_changed = 1;
    } else if (app_config.mode == MODE_RADIO) {
        if (radio_link_state < LINK_PAIRED) {
            if (last_connection_status != STATUS_PAIRING)
                app_config.notify = 1;
        } else if (radio_link_state == LINK_PAIRED) {
            if (!peer_synced) {
                if (last_connection_status != STATUS_UNSYNCED)
                    app_config.notify = 1;
            } else if (last_connection_status != STATUS_SYNCED)
                app_config.notify = 1;
        }
    }

    if (mode_changed) {
        previous_mode = app_config.mode;
        app_config.notify = 1;
    } else if (!app_config.notify)
        return;
    send_link_status();
}

static inline void update_packet_counts(void)
{
    if (app_config.packet_counts == COUNTS_OFF)
        return;
    if (app_config.packet_counts == COUNTS_RUNNING) {
        if (!clock_time_exceed(sample_start, SAMPLE_INTERVAL_US))
            return;
        DiagnosticReport cmd = {{SYNC_FIRST, SYNC_SECOND, CMD_PACKET_COUNTS, DIAG_SAMPLE}};
        cmd.packets.controller_tx = counter_bytes(packet_counter.sent + 1);
        cmd.packets.controller_rx = counter_bytes(packet_counter.received);
        if (queue_command(&radio_command_queue, cmd.bytes, sizeof cmd) == QUEUE_COMMAND_QUEUED) {
            sample_start = clock_time();
            app_config.packet_counts = COUNTS_SEND_RESET;
        }
    } else if (app_config.packet_counts == COUNTS_SEND_RESET) {
        restart_packet_counts(COUNTS_RESTART);
    }
}

static inline void update_channel_stats(void)
{
    if (!clock_time_exceed(channel_stats_tick, SAMPLE_INTERVAL_US))
        return;
    channel_stats_tick = clock_time();
    if (app_config.channel_stats && !queue_size(&radio_command_queue)) {
        DiagnosticReport cmd = {{SYNC_FIRST, SYNC_SECOND, CMD_CHANNEL_STATS, DIAG_SAMPLE}};
        cmd.link.timeouts = counter_bytes(rx_window_timeouts);
        for (int i = 0; i < CHANNEL_COUNT; i++)
            cmd.link.misses[i] = current_misses[i];
        cmd.link.suffix = 2;
        queue_command(&radio_command_queue, cmd.bytes, sizeof cmd);
    }
    score_channels();
    rx_window_timeouts = 0;
    memset(current_misses, 0, sizeof current_misses);
}

static inline void run_radio(void)
{
    if (remote_seq_advanced) {
        remote_seq_advanced = 0;
        if (queue_size(&radio_command_queue)) {
            Command *entry = queue_front(&radio_command_queue);
            if (entry->repeats && !--entry->repeats)
                queue_pop(&radio_command_queue);
        }
    }
    update_packet_counts();
    service_tx();
    update_channel_stats();
}

static inline void service_controller(void)
{
    if (app_config.mode == MODE_RADIO)
        run_radio();
    else if (app_config.mode == MODE_USB)
        repeat_output();
    else if (app_config.mode == MODE_EMI)
        process_tone();
}

static void check_sleep(void)
{
    if (app_config.mode == MODE_EMI || gpio_read(WAKE_PIN))
        return;
    sleep_us(WAKE_DEBOUNCE_US);
    if (!gpio_read(WAKE_PIN)) {
        usb_dp_pullup_en(0);
        cpu_sleep_wakeup_and_longsleep(DEEPSLEEP_MODE, PM_WAKEUP_PAD, PM_TICK_STIMER_16M, 0);
    }
}

void run_cycle(void)
{
    service_uart();
    expire_output();
    poll_usb();
    service_vendor();
    update_path();
    service_gamepad();
    service_vibration();
    check_sleep();
    service_controller();
    if (app_config.mode != MODE_EMI)
        notify_controller();
}
