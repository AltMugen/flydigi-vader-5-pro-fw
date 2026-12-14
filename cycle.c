/* Controller-side RF main loop. Timing is in ticks of the stock 16 MHz timer.
 * The notify path also handles a pending report from the previous iteration. */
#include <string.h>
#include "platform.h"
#include "b80_registers.h"
#include "protocol.h"
#include "rf_layout.h"

extern void expire_output(void), poll_usb(void), service_vendor(void), update_path(void);
extern void repeat_output(void), score_channels(void), drop_link(void), service_tx(void);
extern int clear_unit(void);
extern u8 uart_reply(u8, const void *), byte_sum(const u8 *, unsigned), analog_read(u8);
extern void sleep_us(u32), analog_write(u8, u8), rf_emi_stop(void), single_tone(u8, signed char);
extern void (*sleep_hook)(u32, u32, u32, u32);
extern u8 config[], emi_state[3], previous_mode, seq_changed;
extern u8 link_up, link_state, system_ready, start_state, previous_link;
extern u32 system_tick, score_tick, count_start, stats_tick;
extern volatile u16 timeout_count;
extern u16 channel_misses[10] __attribute__((aligned(4)));
extern u16 bad_frames, stat_3ada, stat_39a8, stat_3954[4], stat_2fea, stat_31dc;
extern u16 stat_2ffa, stat_31e8, stat_2f84, stat_2fe0, stat_2fe2;

static inline void run_radio(void)
{
    if (seq_changed) {
        seq_changed = 0;
        if (queue_size(&command_queue)) {
            u8 *entry = queue_front(&command_queue);
            if (entry[1] && !--entry[1])
                queue_pop(&command_queue);
        }
    }
    if (config[CFG_PACKET_COUNTS]) {
        if (config[CFG_PACKET_COUNTS] == 1) {
            if (SYSTEM_TICK - count_start > TICKS_MS(1000)) {
                u8 cmd[REPORT_SIZE] = {0};
                cmd[0] = SYNC_FIRST;
                cmd[1] = SYNC_SECOND;
                cmd[2] = CMD_PACKET_COUNTS;
                cmd[3] = 1;
                cmd[5] = packet_counter.sent + 1;
                cmd[6] = (packet_counter.sent + 1) >> 8;
                cmd[9] = packet_counter.received;
                cmd[10] = packet_counter.received >> 8;
                if (queue_command(&command_queue, cmd, REPORT_SIZE)) {
                    count_start = SYSTEM_TICK;
                    config[CFG_PACKET_COUNTS] = 2;
                }
            }
        } else if (config[CFG_PACKET_COUNTS] == 2) {
            u8 cmd[REPORT_SIZE] = {0};
            cmd[0] = SYNC_FIRST;
            cmd[1] = SYNC_SECOND;
            cmd[2] = CMD_PACKET_COUNTS;
            cmd[3] = 6;
            cmd[4] = 3;
            if (queue_command(&command_queue, cmd, REPORT_SIZE)) {
                config[CFG_PACKET_COUNTS] = 3;
                packet_counter.sent = 0;
                packet_counter.received = 0;
                count_start = SYSTEM_TICK;
            }
        }
    }
    service_tx();
    if (SYSTEM_TICK - score_tick > TICKS_MS(1000)) {
        score_tick = SYSTEM_TICK;
        if (config[CFG_CHANNEL_STATS] == 1 && !queue_size(&command_queue)) {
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
            queue_command(&command_queue, cmd, REPORT_SIZE);
        }
        score_channels();
        timeout_count = 0;
        memset(channel_misses, 0, 20);
    }
}

static int is_emi(int mode)
{
    if (mode == MODE_EMI)
        return 1;
    return 0;
}

static inline void start_tone(void)
{
    single_tone(emi_state[2], emi_state[1]);
    emi_state[0] = 2;
}

static inline void notify_controller(void)
{
    if (system_ready == 1) {
        if (SYSTEM_TICK - system_tick <= TICKS_MS(500))
            return;
        system_tick = SYSTEM_TICK;
        config[CFG_NOTIFY] = 1;
        if (!start_state || !--start_state)
            system_ready = 0;
    }
    if (config[CFG_FORGET_PEER] == 1) {
        clear_unit();
        drop_link();
        link_state = LINK_PAIRING;
        config[CFG_FORGET_PEER] = 0;
        config[CFG_NOTIFY] = 1;
    } else if (config[CFG_MODE] != previous_mode) {
        previous_mode = config[CFG_MODE];
        config[CFG_NOTIFY] = 1;
        goto notify;
    } else if (config[CFG_MODE] == MODE_RADIO) {
        if (link_state < LINK_PAIRED) {
            if (previous_link != 2)
                config[CFG_NOTIFY] = 1;
        } else if (link_state == LINK_PAIRED) {
            if (!link_up) {
                if (previous_link != 1)
                    config[CFG_NOTIFY] = 1;
            } else if (link_up == 1 && previous_link != 3)
                config[CFG_NOTIFY] = 1;
        }
    }
    if (!config[CFG_NOTIFY])
        return;

notify:
    {
        u8 msg[REPORT_SIZE] = {0};
        msg[0] = SYNC_FIRST;
        msg[1] = SYNC_SECOND;
        msg[2] = CMD_INPUT;
        msg[3] = INPUT_LINK_STATUS;
        if (config[CFG_MODE] == MODE_USB) {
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
        config[CFG_NOTIFY] = 0;
    }
}

void run_cycle(void)
{
    expire_output();
    poll_usb();
    service_vendor();
    update_path();
    if (config[CFG_MODE] != MODE_EMI && !(GPIO_B_IN & 1)) {
        sleep_us(10000);
        if (!(GPIO_B_IN & 1)) {
            analog_write(11, analog_read(11) & 127);
            sleep_hook(0x30, 1, 0, 0);
        }
    }

    const int mode = config[CFG_MODE];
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
    if (config[CFG_MODE] == MODE_EMI)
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
