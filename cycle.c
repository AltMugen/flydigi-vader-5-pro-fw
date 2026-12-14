/* Main loop. The 16 MHz timer also drives periodic status reports. */
#include <string.h>
#include "driver.h"
#include "app.h"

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

u8 previous_mode = MODE_RADIO;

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
    if (app_config.forget_peer == 1) {
        clear_unit();
        drop_link();
        radio_link_state = LINK_PAIRING;
        app_config.forget_peer = 0;
        app_config.notify = 1;
    } else if (app_config.mode != previous_mode) {
        previous_mode = app_config.mode;
        app_config.notify = 1;
        goto notify;
    } else if (app_config.mode == MODE_RADIO) {
        if (radio_link_state < LINK_PAIRED) {
            if (last_connection_status != 2)
                app_config.notify = 1;
        } else if (radio_link_state == LINK_PAIRED) {
            if (!peer_synced) {
                if (last_connection_status != 1)
                    app_config.notify = 1;
            } else if (peer_synced == 1 && last_connection_status != 3)
                app_config.notify = 1;
        }
    }
    if (!app_config.notify)
        return;

notify:
    {
        u8 msg[REPORT_SIZE] = {0};
        msg[0] = SYNC_FIRST;
        msg[1] = SYNC_SECOND;
        msg[2] = CMD_INPUT;
        msg[3] = INPUT_LINK_STATUS;
        if (app_config.mode == MODE_USB) {
            msg[4] = 1;
            msg[5] = 2;
        } else {
            msg[4] = 2;
            if (radio_link_state < LINK_PAIRED) {
                msg[5] = 2;
                last_connection_status = 2;
            } else if (!peer_synced) {
                msg[5] = 0;
                last_connection_status = 1;
            } else {
                msg[5] = 1;
                last_connection_status = 3;
            }
        }
        msg[6] = RF_VERSION_LO;
        msg[7] = RF_VERSION_HI;
        msg[REPORT_SIZE - 1] = byte_sum(msg + 2, REPORT_SUM_BYTES);
        uart_reply(REPORT_SIZE, msg);
        app_config.notify = 0;
    }
}

static inline void start_tone(void)
{
    single_tone(emi.power, emi.channel);
    emi.state = TONE_RUNNING;
}

static int is_emi(int mode)
{
    if (mode == MODE_EMI)
        return 1;
    return 0;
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
    if (app_config.packet_counts) {
        if (app_config.packet_counts == COUNTS_RUNNING) {
            if (clock_time_exceed(sample_start, 1000 * 1000)) {
                u8 cmd[REPORT_SIZE] = {0};
                cmd[0] = SYNC_FIRST;
                cmd[1] = SYNC_SECOND;
                cmd[2] = CMD_PACKET_COUNTS;
                cmd[3] = 1;
                cmd[5] = packet_counter[PACKETS_SENT] + 1;
                cmd[6] = (packet_counter[PACKETS_SENT] + 1) >> 8;
                cmd[9] = packet_counter[PACKETS_RECEIVED];
                cmd[10] = packet_counter[PACKETS_RECEIVED] >> 8;
                if (queue_command(&radio_command_queue, cmd, REPORT_SIZE)) {
                    sample_start = clock_time();
                    app_config.packet_counts = COUNTS_SEND_RESET;
                }
            }
        } else if (app_config.packet_counts == COUNTS_SEND_RESET) {
            u8 cmd[REPORT_SIZE] = {0};
            cmd[0] = SYNC_FIRST;
            cmd[1] = SYNC_SECOND;
            cmd[2] = CMD_PACKET_COUNTS;
            cmd[3] = 6;
            cmd[4] = 3;
            if (queue_command(&radio_command_queue, cmd, REPORT_SIZE)) {
                app_config.packet_counts = COUNTS_RESTART;
                packet_counter[PACKETS_SENT] = 0;
                packet_counter[PACKETS_RECEIVED] = 0;
                sample_start = clock_time();
            }
        }
    }
    service_tx();
    if (clock_time_exceed(channel_stats_tick, 1000 * 1000)) {
        channel_stats_tick = clock_time();
        if (app_config.channel_stats == 1 && !queue_size(&radio_command_queue)) {
            u8 cmd[REPORT_SIZE] = {0};
            cmd[0] = SYNC_FIRST;
            cmd[1] = SYNC_SECOND;
            cmd[2] = CMD_CHANNEL_STATS;
            cmd[3] = 1;
            cmd[5] = rx_window_timeouts;
            cmd[6] = rx_window_timeouts >> 8;
            for (int i = 0; i < CHANNEL_COUNT; i++)
                cmd[i + 7] = current_misses[i];
            cmd[17] = 2;
            queue_command(&radio_command_queue, cmd, REPORT_SIZE);
        }
        score_channels();
        rx_window_timeouts = 0;
        memset(current_misses, 0, sizeof current_misses);
    }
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
            rf_emi_stop();
            sleep_us(50000);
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
            rf_emi_stop();
            sleep_us(50000);
            emi.state = TONE_IDLE;
            break;
    }
    return 1;
}

void run_cycle(void)
{
    expire_output();
    poll_usb();
    service_vendor();
    update_path();
    if (app_config.mode != MODE_EMI && !(reg_gpio_pb_in & 1)) {
        sleep_us(10000);
        if (!(reg_gpio_pb_in & 1)) {
            analog_write(11, analog_read(11) & 127);
            cpu_sleep_wakeup_and_longsleep(0x30, 1, 0, 0);
        }
    }

    const int mode = app_config.mode;
    if (mode == MODE_RADIO)
        run_radio();
    else if (mode == MODE_USB)
        repeat_output();
    else if (is_emi(mode)) {
        if (emi.state == TONE_START) {
            start_tone();
        } else if (emi.state == TONE_RESTART) {
            rf_emi_stop();
            sleep_us(50000);
            start_tone();
        }
    } else {
        goto notify;
    }
    /* The active mode is sampled again even when EMI was idle. */
    if (app_config.mode == MODE_EMI)
        goto stats;
notify:
    notify_controller();
stats:
    if (clock_time_exceed(stats_tick, 1000 * 1000)) {
        stats_tick = clock_time();
        stat_0x843ADA = 0;
        stat_0x8439A8 = 0;
        stat_0x843954[0] = 0;
        stat_0x843954[1] = 0;
        stat_0x843954[2] = 0;
        stat_0x843954[3] = 0;
        stat_0x842FEA = 0;
        stat_0x8431DC = 0;
        stat_0x842FFA = 0;
        stat_0x8431E8 = 0;
        rx_bad_checksums = 0;
        stat_0x842F84 = 0;
        stat_0x842FE0 = 0;
        stat_0x842FE2 = 0;
    }
}
