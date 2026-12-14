#include <string.h>
#include "driver.h"
#include "receiver.h"

u16 usb_count;

/* The checksum only reads its input. */
extern u8 byte_sum(const u8 *p, unsigned n) __attribute__((pure));

static inline void acknowledge(u8 seq)
{
    if (seq != sequence) {
        if (++sequence_errors >= 5000) {
            sequence_errors = 0;
            sequence = seq;
            switch (sent_kind) {
                case REPLY_QUEUED:
                    if (queue_size(&radio_command_queue))
                        queue_pop(&radio_command_queue);
                    break;
                default:
                    break;
            }
            sent_kind = REPLY_NONE;
            sent_slot = NO_SLOT;
        }
        return;
    }
    sequence_errors = 0;
    if (sequence == 255)
        sequence = 0;
    else
        ++sequence;
    /* Both volatile kind reads and both token reads occur in the factory ISR. */
    if (next_kind == REPLY_TIMED && next_kind == REPLY_TIMED && sent_kind == REPLY_TIMED &&
        next_slot == sent_slot) {
        (void)next_token;
        (void)sent_token;
    }
    u8 kind = sent_kind;
    switch (kind) {
        case REPLY_QUEUED: {
            if (!queue_size(&radio_command_queue))
                break;
            Command *cmd = queue_front(&radio_command_queue);
            if (cmd->repeats) {
                if (--cmd->repeats) {
                    sent_sequence = sequence;
                    return;
                }
                queue_pop(&radio_command_queue);
            }
        } break;
        case REPLY_TIMED: {
            u8 slot = sent_slot, token = sent_token;
            if (slot < PENDING_SLOTS && pending[slot].status.active &&
                pending[slot].status.token == token)
                pending[slot].status.active = 0;
            if (next_kind == REPLY_TIMED && slot == next_slot && token == next_token) {
                next_kind = REPLY_SHORT;
                next_slot = NO_SLOT;
                next_token = 0;
                next_ready = 1;
                short_reply();
            }
        }
    }
    sent_kind = REPLY_NONE;
    sent_slot = NO_SLOT;
}

static inline void sample_channel(void)
{
    unsigned i = channel_info(1);
    if (!channel_report[5 + 2 * i]) {
        channel_report[5 + 2 * i] = channel_info(2);
        channel_report[6 + 2 * i] = get_rssi();
        if (++channel_samples >= 10) {
            channel_report[0] = SYNC_FIRST;
            channel_report[1] = SYNC_SECOND;
            channel_report[2] = CMD_CHANNEL_REPORT;
            channel_report[3] = 1;
            channel_report[4] = 0;
            if (clock_time_exceed(channel_tick, 100000)) {
                channel_tick = clock_time();
                send_controller(channel_report, 32);
            }
            channel_samples = 0;
            memset(channel_report, 0, sizeof channel_report);
        }
    }
}

static inline void process_input(u8 *p, u8 n)
{
    FullInput *input = (FullInput *)(p + 3);
    u8 groups = input->groups;
    if (groups & GROUP_GAMEPAD) {
        mode_delay = 0;
        if (receiver_config.report_stats == REPORT_STATS_RUNNING)
            count_report(REPORT_RECEIVED);
        u8 report[XINPUT_SIZE] = {0};
        report[1] = sizeof report;
        memcpy(report + 2, p + 5, 2);
        memcpy(report + 4, p + 9, 10);
        if (memcmp(last_gamepad, report, sizeof report)) {
            memcpy(last_gamepad, report, sizeof report);
            memcpy(input_buffer.xinput, report, report[1]);
            input_ready = 1;
        }
    }
    u8 high = n > 30 ? p[30] : 0;
    if (groups & GROUP_DESKTOP) {
        idle_reports = 0;
        last_desktop_tick = clock_time();
        merge_desktop(groups & GROUP_DESKTOP, input, high, &desktop_held);
        stage_input();
        u8 scroll = input->extra >> 8;
        if ((groups & MOUSE) && (input->dx || input->dy || scroll)) {
            desktop_input.dx = input->dx;
            desktop_input.dy = input->dy;
            desktop_input.mouse = desktop_held.mouse;
            wheel = scroll;
            if (!(dirty_groups & MOUSE))
                desktop_dirty_mask |= MOUSE;
        }
    } else if (!desktop_empty(&desktop_held)) {
        if (++idle_reports >= 2) {
            clear_desktop(&desktop_held);
            idle_reports = 0;
            stage_input();
        }
    } else
        idle_reports = 0;
}

_attribute_ram_code_sec_ void route_input(u8 *p, u8 n)
{
    commit_response();
    acknowledge(p[n - 2]);
    if (n <= 4)
        return;
    if (receiver_config.channel_stats == 1)
        sample_channel();
    if (p[0] == SYNC_FIRST && p[1] == SYNC_SECOND) {
        if (p[2] == CMD_INPUT && p[3] == INPUT_AXIS_MODE) {
            axis_mode = p[4];
            return;
        }
        if (p[2] != CMD_EF && !(p[2] == CMD_INPUT && p[3] == INPUT_FULL)) {
            if (!report_changed(p, n - 2))
                return;
            report_delay = 900;
        }
        if (p[2] == CMD_EF) {
            /* Preserve the original copy length and single shared EF buffer. */
            memcpy(ef_data, p, n);
            ef_pending = 1;
        } else if (p[2] == CMD_INPUT) {
            if (p[3] != INPUT_FULL)
                goto enqueue;
            process_input(p, n);
        } else if (p[2] == CMD_PACKET_COUNTS) {
            if (p[3] == 6 && p[4] == 3) {
                if (receiver_config.packet_counts != COUNT_START) {
                    receiver_config.packet_counts = COUNT_START;
                    reset_stats();
                }
                return;
            }
            u8 report[32] = {0};
            const PacketStats *stats = get_stats();
            memcpy(report, p, n);
            report[COUNT_RECEIVER_RX] = stats->rx + 1;
            report[COUNT_RECEIVER_RX + 1] = (stats->rx + 1) >> 8;
            report[COUNT_RECEIVER_TX] = stats->tx;
            report[COUNT_RECEIVER_TX + 1] = stats->tx >> 8;
            send_controller(report, 32);
            if (receiver_config.packet_counts == COUNT_START)
                receiver_config.packet_counts = COUNT_REPORT;
            return;
        } else {
            switch (p[2]) {
                case 1:
                    p[17] = RECEIVER_VERSION_HI;
                    p[18] = RECEIVER_VERSION_LO;
                    p[31] = byte_sum(p + 2, 29);
                    break;
            }
        enqueue:
            if (n > 32)
                n = 32;
            queue_command(&uart_reply_queue, p, n);
        }
    } else if (!p[0] && p[1] == 20) {
        mode_delay = 0;
        if (receiver_config.report_stats == REPORT_STATS_RUNNING)
            count_report(REPORT_RECEIVED);
        raw_length = n;
        if (!memcmp(last_raw, p, 20))
            return;
        memcpy(last_raw, p, 20);
        memcpy(input_buffer.raw, p, n);
        input_ready = 1;
    }
    received = 1;
}
