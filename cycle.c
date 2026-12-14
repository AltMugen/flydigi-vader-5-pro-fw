/* Main loop. The 16 MHz timer also drives periodic status reports. */
#include <string.h>
#include "driver.h"
#include "app.h"
#include "radio.h"

ToneTest emi = {.state = TONE_IDLE};
u8 startup_pending = 0;
u8 pairing_enabled = 0;
u8 update_enabled = 0;

u8 transmit_state = TX_IDLE;
u8 rf_tx_staged = 0;
u8 ef_in_flight = 0;
u32 rx_valid_count = 0;
u16 stat_0x8431E8 = 0;

u8 reserved_after_stats[76];
u16 stat_0x8439A8;
u8 reserved_after_stat_39a8[8];

/* Cached states used to detect changes before sending an EE/F0 report. */
enum { STATUS_UNSYNCED = 1, STATUS_PAIRING, STATUS_SYNCED };
static u8 previous_mode = MODE_RADIO;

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
    uart_reply(REPORT_SIZE, msg.bytes);
    app_config.notify = 0;
}

static inline void notify_controller(void)
{
    if (startup_pending == 1) {
        if (!clock_time_exceed(system_notify_time, 500 * 1000))
            return;
        system_notify_time = clock_time();
        app_config.notify = 1;
        if (!link_status_reports || !--link_status_reports)
            startup_pending = 0;
    }

    int mode_changed = 0;
    if (app_config.forget_peer == 1) {
        clear_unit();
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
            } else if (peer_synced == 1 && last_connection_status != STATUS_SYNCED)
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

static inline void stop_tone(void)
{
    rf_emi_stop();
    sleep_us(50 * 1000);
}

static inline void start_tone(void)
{
    single_tone(emi.power, emi.channel);
    emi.state = TONE_RUNNING;
}

static void process_tone(void)
{
    switch (emi.state) {
        case TONE_START:
            start_tone();
            break;
        case TONE_RESTART:
            stop_tone();
            start_tone();
            break;
    }
}

static inline void update_packet_counts(void)
{
    if (app_config.packet_counts == COUNTS_OFF)
        return;
    if (app_config.packet_counts == COUNTS_RUNNING) {
        if (!clock_time_exceed(sample_start, 1000 * 1000))
            return;
        u8 cmd[REPORT_SIZE] = {SYNC_FIRST, SYNC_SECOND, CMD_PACKET_COUNTS, 1};
        enum { SENT_OFFSET = 5, RECEIVED_OFFSET = 9 };
        const int sent = packet_counter[PACKETS_SENT] + 1;
        cmd[SENT_OFFSET] = sent;
        cmd[SENT_OFFSET + 1] = sent >> 8;
        const u16 received = packet_counter[PACKETS_RECEIVED];
        cmd[RECEIVED_OFFSET] = received;
        cmd[RECEIVED_OFFSET + 1] = received >> 8;
        if (queue_command(&radio_command_queue, cmd, REPORT_SIZE)) {
            sample_start = clock_time();
            app_config.packet_counts = COUNTS_SEND_RESET;
        }
    } else if (app_config.packet_counts == COUNTS_SEND_RESET) {
        u8 cmd[REPORT_SIZE] = {SYNC_FIRST, SYNC_SECOND, CMD_PACKET_COUNTS, 6, 3};
        reset_packet_counts(cmd, COUNTS_RESTART);
    }
}

static inline void update_channel_stats(void)
{
    if (!clock_time_exceed(channel_stats_tick, 1000 * 1000))
        return;
    channel_stats_tick = clock_time();
    if (app_config.channel_stats == 1 && !queue_size(&radio_command_queue)) {
        u8 cmd[REPORT_SIZE] = {SYNC_FIRST, SYNC_SECOND, CMD_CHANNEL_STATS, 1};
        enum { TIMEOUTS_OFFSET = 5, MISSES_OFFSET = 7 };
        /* Stock samples this volatile counter once per byte. */
        cmd[TIMEOUTS_OFFSET] = rx_window_timeouts;
        cmd[TIMEOUTS_OFFSET + 1] = rx_window_timeouts >> 8;
        for (int i = 0; i < CHANNEL_COUNT; i++)
            cmd[MISSES_OFFSET + i] = current_misses[i];
        cmd[MISSES_OFFSET + CHANNEL_COUNT] = 2;
        queue_command(&radio_command_queue, cmd, REPORT_SIZE);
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

void read_mode(u8 *power, u8 *channel)
{
    *power = emi.power;
    *channel = emi.channel;
}

u8 set_test_mode(u8 command, u8 power, u8 channel)
{
    switch (command) {
        case TONE_EXIT:
            stop_tone();
            emi.state = TONE_IDLE;
            emi.channel = 0;
            emi.power = 0;
            app_config.mode = MODE_USB;
            break;
        case TONE_SET:
            if (emi.state == TONE_IDLE) {
                emi.state = TONE_START;
                emi.channel = channel;
                emi.power = power;
                app_config.mode = MODE_EMI;
            } else if (emi.state == TONE_RUNNING) {
                emi.state = TONE_RESTART;
                emi.channel = channel;
                emi.power = power;
            }
            break;
        case TONE_STOP:
            stop_tone();
            emi.state = TONE_IDLE;
            break;
    }
    return 1;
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

static void reset_stats(void)
{
    if (!clock_time_exceed(stats_tick, 1000 * 1000))
        return;
    stats_tick = clock_time();
    stat_0x843ADA = 0;
    stat_0x8439A8 = 0;
    for (int i = 0; i < 4; i++)
        stat_0x843954[i] = 0;
    stat_0x842FEA = 0;
    stat_0x8431DC = 0;
    stat_0x842FFA = 0;
    stat_0x8431E8 = 0;
    rx_bad_checksums = 0;
    stat_0x842F84 = 0;
    stat_0x842FE0 = 0;
    stat_0x842FE2 = 0;
}

static void check_sleep(void)
{
    if (app_config.mode == MODE_EMI || gpio_read(GPIO_PB0))
        return;
    sleep_us(10 * 1000);
    if (!gpio_read(GPIO_PB0)) {
        usb_dp_pullup_en(0);
        cpu_sleep_wakeup_and_longsleep(DEEPSLEEP_MODE, PM_WAKEUP_PAD, PM_TICK_STIMER_16M, 0);
    }
}

void run_cycle(void)
{
    expire_output();
    poll_usb();
    service_vendor();
    update_path();
    check_sleep();
    service_controller();
    if (app_config.mode != MODE_EMI)
        notify_controller();
    reset_stats();
}
