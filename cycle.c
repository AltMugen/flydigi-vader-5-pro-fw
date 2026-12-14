/* Main loop. The 16 MHz timer also drives periodic status reports. */
#include <string.h>
#include "driver.h"
#include "app.h"
#include "b80_registers.h"

u8 reserved_after_stats[76];
u16 stat_39a8;
u8 reserved_after_stat_39a8[8];

u8 previous_mode = MODE_RADIO;

static inline void notify_controller(void)
{
    if (system_ready == 1) {
        if (SYSTEM_TICK - system_tick <= TICKS_MS(500))
            return;
        system_tick = SYSTEM_TICK;
        app_config[CFG_NOTIFY] = 1;
        if (!start_state || !--start_state)
            system_ready = 0;
    }
    if (app_config[CFG_FORGET_PEER] == 1) {
        clear_unit();
        drop_link();
        link_state = LINK_PAIRING;
        app_config[CFG_FORGET_PEER] = 0;
        app_config[CFG_NOTIFY] = 1;
    } else if (app_config[CFG_MODE] != previous_mode) {
        previous_mode = app_config[CFG_MODE];
        app_config[CFG_NOTIFY] = 1;
        goto notify;
    } else if (app_config[CFG_MODE] == MODE_RADIO) {
        if (link_state < LINK_PAIRED) {
            if (previous_link != 2)
                app_config[CFG_NOTIFY] = 1;
        } else if (link_state == LINK_PAIRED) {
            if (!link_up) {
                if (previous_link != 1)
                    app_config[CFG_NOTIFY] = 1;
            } else if (link_up == 1 && previous_link != 3)
                app_config[CFG_NOTIFY] = 1;
        }
    }
    if (!app_config[CFG_NOTIFY])
        return;

notify:
    {
        u8 msg[REPORT_SIZE] = {0};
        msg[0] = SYNC_FIRST;
        msg[1] = SYNC_SECOND;
        msg[2] = CMD_INPUT;
        msg[3] = INPUT_LINK_STATUS;
        if (app_config[CFG_MODE] == MODE_USB) {
            msg[4] = 1;
            msg[5] = 2;
        } else {
            msg[4] = 2;
            if (link_state < LINK_PAIRED) {
                msg[5] = 2;
                previous_link = 2;
            } else if (!link_up) {
                msg[5] = 0;
                previous_link = 1;
            } else {
                msg[5] = 1;
                previous_link = 3;
            }
        }
        msg[6] = RF_VERSION_LO;
        msg[7] = RF_VERSION_HI;
        msg[REPORT_SIZE - 1] = byte_sum(msg + 2, REPORT_SUM_BYTES);
        uart_reply(REPORT_SIZE, msg);
        app_config[CFG_NOTIFY] = 0;
    }
}

static inline void start_tone(void)
{
    single_tone(emi_state[2], emi_state[1]);
    emi_state[0] = 2;
}

static int is_emi(int mode)
{
    if (mode == MODE_EMI)
        return 1;
    return 0;
}

static inline void run_radio(void)
{
    if (seq_changed) {
        seq_changed = 0;
        if (queue_size(&radio_command_queue)) {
            u8 *entry = queue_front(&radio_command_queue);
            if (entry[1] && !--entry[1])
                queue_pop(&radio_command_queue);
        }
    }
    if (app_config[CFG_PACKET_COUNTS]) {
        if (app_config[CFG_PACKET_COUNTS] == 1) {
            if (SYSTEM_TICK - count_start > TICKS_MS(1000)) {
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
                    count_start = SYSTEM_TICK;
                    app_config[CFG_PACKET_COUNTS] = 2;
                }
            }
        } else if (app_config[CFG_PACKET_COUNTS] == 2) {
            u8 cmd[REPORT_SIZE] = {0};
            cmd[0] = SYNC_FIRST;
            cmd[1] = SYNC_SECOND;
            cmd[2] = CMD_PACKET_COUNTS;
            cmd[3] = 6;
            cmd[4] = 3;
            if (queue_command(&radio_command_queue, cmd, REPORT_SIZE)) {
                app_config[CFG_PACKET_COUNTS] = 3;
                packet_counter[PACKETS_SENT] = 0;
                packet_counter[PACKETS_RECEIVED] = 0;
                count_start = SYSTEM_TICK;
            }
        }
    }
    service_tx();
    if (SYSTEM_TICK - score_tick > TICKS_MS(1000)) {
        score_tick = SYSTEM_TICK;
        if (app_config[CFG_CHANNEL_STATS] == 1 && !queue_size(&radio_command_queue)) {
            u8 cmd[REPORT_SIZE] = {0};
            cmd[0] = SYNC_FIRST;
            cmd[1] = SYNC_SECOND;
            cmd[2] = CMD_CHANNEL_STATS;
            cmd[3] = 1;
            cmd[5] = timeout_count;
            cmd[6] = timeout_count >> 8;
            for (int i = 0; i < CHANNEL_COUNT; i++)
                cmd[i + 7] = channel_misses[i];
            cmd[17] = 2;
            queue_command(&radio_command_queue, cmd, REPORT_SIZE);
        }
        score_channels();
        timeout_count = 0;
        memset(channel_misses, 0, sizeof channel_misses);
    }
}

void read_mode(u8 *a, u8 *b)
{
    *a = emi_state[2];
    *b = emi_state[1];
}

u8 set_test_mode(u8 command, u8 a, u8 b)
{
    switch (command) {
        case 0:
            rf_emi_stop();
            sleep_us(50000);
            emi_state[0] = 0;
            emi_state[1] = 0;
            emi_state[2] = 0;
            app_config[CFG_MODE] = MODE_USB;
            break;
        case 1:
            if (emi_state[0] == 0) {
                emi_state[0] = 1;
                emi_state[1] = b;
                emi_state[2] = a;
                app_config[CFG_MODE] = MODE_EMI;
            } else if (emi_state[0] == 2) {
                emi_state[0] = 3;
                emi_state[1] = b;
                emi_state[2] = a;
            }
            break;
        case 2:
            rf_emi_stop();
            sleep_us(50000);
            emi_state[0] = 0;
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
    if (app_config[CFG_MODE] != MODE_EMI && !(GPIO_B_IN & 1)) {
        sleep_us(10000);
        if (!(GPIO_B_IN & 1)) {
            analog_write(11, analog_read(11) & 127);
            cpu_sleep_wakeup_and_longsleep(0x30, 1, 0, 0);
        }
    }

    const int mode = app_config[CFG_MODE];
    if (mode == MODE_RADIO)
        run_radio();
    else if (mode == MODE_USB)
        repeat_output();
    else if (is_emi(mode)) {
        if (emi_state[0] == 1) {
            start_tone();
        } else if (emi_state[0] == 3) {
            rf_emi_stop();
            sleep_us(50000);
            start_tone();
        }
    } else {
        goto notify;
    }
    /* The active mode is sampled again even when EMI was idle. */
    if (app_config[CFG_MODE] == MODE_EMI)
        goto stats;
notify:
    notify_controller();
stats:
    if (SYSTEM_TICK - stats_tick > TICKS_MS(1000)) {
        stats_tick = SYSTEM_TICK;
        stat_3ada = 0;
        stat_39a8 = 0;
        stat_3954[0] = 0;
        stat_3954[1] = 0;
        stat_3954[2] = 0;
        stat_3954[3] = 0;
        stat_2fea = 0;
        stat_31dc = 0;
        stat_2ffa = 0;
        stat_31e8 = 0;
        bad_frames = 0;
        stat_2f84 = 0;
        stat_2fe0 = 0;
        stat_2fe2 = 0;
    }
}
