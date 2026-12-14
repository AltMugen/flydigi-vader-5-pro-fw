#include <string.h>
#include "driver.h"
#include "receiver.h"
#include "scheduler.h"

u16 usb_count;
volatile u8 sent_command_slot = NO_SLOT, next_command_slot = NO_SLOT;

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
                    if (queue_size(&radio_tx_queue))
                        queue_pop(&radio_tx_queue);
                    break;
                default:
                    break;
            }
            sent_kind = REPLY_NONE;
            sent_command_slot = NO_SLOT;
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
        next_command_slot == sent_command_slot) {
        (void)next_token;
        (void)sent_token;
    }
    u8 kind = sent_kind;
    switch (kind) {
        case REPLY_QUEUED: {
            if (!queue_size(&radio_tx_queue))
                break;
            Command *cmd = queue_front(&radio_tx_queue);
            if (cmd->repeats) {
                if (--cmd->repeats) {
                    sent_sequence = sequence;
                    return;
                }
                queue_pop(&radio_tx_queue);
            }
        } break;
        case REPLY_TIMED: {
            u8 ack_slot = sent_command_slot, token = sent_token;
            if (ack_slot < PENDING_SLOTS && pending[ack_slot].status.active &&
                pending[ack_slot].status.token == token)
                pending[ack_slot].status.active = 0;
            if (next_kind == REPLY_TIMED && ack_slot == next_command_slot && token == next_token) {
                next_kind = REPLY_SHORT;
                next_command_slot = NO_SLOT;
                next_token = 0;
                next_ready = 1;
                short_reply();
            }
        }
    }
    sent_kind = REPLY_NONE;
    sent_command_slot = NO_SLOT;
}

static inline void sample_channel(void)
{
    unsigned i = channel_info(CHANNEL_INDEX);
    enum {
        FIRST_CHANNEL = offsetof(DiagnosticReport, samples[0].channel),
        FIRST_RSSI = offsetof(DiagnosticReport, samples[0].rssi),
        STRIDE = sizeof(ChannelSample)
    };
    if (!channel_report.bytes[FIRST_CHANNEL + STRIDE * i]) {
        channel_report.bytes[FIRST_CHANNEL + STRIDE * i] = channel_info(CHANNEL_NUMBER);
        channel_report.bytes[FIRST_RSSI + STRIDE * i] = get_rssi();
        if (++channel_samples >= CHANNEL_COUNT) {
            channel_report.sync[0] = SYNC_FIRST;
            channel_report.sync[1] = SYNC_SECOND;
            channel_report.command = CMD_CHANNEL_REPORT;
            channel_report.type = DIAG_SAMPLE;
            channel_report.operation = 0;
            if (clock_time_exceed(channel_tick, 100000)) {
                channel_tick = clock_time();
                send_controller(channel_report.bytes, sizeof channel_report);
            }
            channel_samples = 0;
            memset(channel_report.bytes, 0, sizeof channel_report);
        }
    }
}

static inline void process_input(u8 *p, u8 n)
{
    FullInput *input = (FullInput *)(p + offsetof(Report, input));
    u8 groups = input->groups;
    if (groups & GROUP_GAMEPAD) {
        mode_delay = MOTION_IDLE;
        if (receiver_config.report_stats == REPORT_STATS_RUNNING)
            count_report(REPORT_RECEIVED);
        XReport report = {.len = sizeof report};
        memcpy(&report.buttons_lo, p + offsetof(Report, input.buttons), sizeof input->buttons);
        /* Triggers and four stick axes are contiguous in both formats. */
        enum { ANALOG_BYTES = offsetof(XReport, tail) - offsetof(XReport, lt) };
        memcpy(&report.lt, p + offsetof(Report, input.lt), ANALOG_BYTES);
        if (memcmp(last_gamepad, &report, sizeof report)) {
            memcpy(last_gamepad, &report, sizeof report);
            memcpy(input_buffer.xinput, &report, report.len);
            input_ready = 1;
        }
    }
    enum { SYSTEM_HIGH = offsetof(Report, input.system.high) };
    u8 high = n > SYSTEM_HIGH ? p[SYSTEM_HIGH] : 0;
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

static inline void forward_packet_counts(const u8 *p, u8 n)
{
    if (p[3] == DIAG_CONTROL && p[4] == DIAG_RESET) {
        if (receiver_config.packet_counts != PACKET_COUNTS_RUNNING) {
            receiver_config.packet_counts = PACKET_COUNTS_RUNNING;
            reset_stats();
        }
        return;
    }
    /* Include this frame in the reported total before entering REPORTED. */
    u8 report[REPORT_SIZE] = {0};
    const PacketStats *stats = get_stats();
    memcpy(report, p, n);
    report[COUNT_RECEIVER_RX] = stats->rx + 1;
    report[COUNT_RECEIVER_RX + 1] = (stats->rx + 1) >> 8;
    report[COUNT_RECEIVER_TX] = stats->tx;
    report[COUNT_RECEIVER_TX + 1] = stats->tx >> 8;
    send_controller(report, sizeof report);
    if (receiver_config.packet_counts == PACKET_COUNTS_RUNNING)
        receiver_config.packet_counts = PACKET_COUNTS_REPORTED;
}

static inline void queue_reply(u8 *p, u8 n)
{
    /* The device info reply carries the high byte first. */
    if (p[2] == CMD_DEVICE_INFO) {
        Report *reply = (Report *)p;
        reply->device_info.receiver_hi = RECEIVER_VERSION_HI;
        reply->device_info.receiver_lo = RECEIVER_VERSION_LO;
        reply->checksum = report_checksum(p);
    }
    if (n > REPORT_SIZE)
        n = REPORT_SIZE;
    queue_command(&usb_reply_queue, p, n);
}

_attribute_ram_code_sec_ void route_input(u8 *p, u8 n)
{
    commit_response();
    acknowledge(p[n - RF_TRAILER_SIZE]);
    if (n <= 4)
        return;
    if (receiver_config.channel_stats == 1)
        sample_channel();
    if (p[0] == SYNC_FIRST && p[1] == SYNC_SECOND) {
        if (p[2] == CMD_INPUT && p[3] == INPUT_AXIS_MODE) {
            axis_filter_mode = p[4];
            return;
        }
        if (p[2] != CMD_EF && !(p[2] == CMD_INPUT && p[3] == INPUT_FULL)) {
            if (!report_changed(p, n - RF_TRAILER_SIZE))
                return;
            report_delay = 900;
        }
        if (p[2] == CMD_EF) {
            /* Preserve the original copy length and single shared EF buffer. */
            memcpy(ef_data, p, n);
            ef_pending = 1;
        } else if (p[2] == CMD_INPUT && p[3] == INPUT_FULL) {
            process_input(p, n);
        } else if (p[2] == CMD_PACKET_COUNTS) {
            forward_packet_counts(p, n);
            return;
        } else {
            queue_reply(p, n);
        }
    } else if (!p[0] && p[1] == XINPUT_SIZE) {
        mode_delay = MOTION_IDLE;
        if (receiver_config.report_stats == REPORT_STATS_RUNNING)
            count_report(REPORT_RECEIVED);
        raw_length = n;
        if (!memcmp(last_raw, p, sizeof last_raw))
            return;
        memcpy(last_raw, p, sizeof last_raw);
        memcpy(input_buffer.raw, p, n);
        input_ready = 1;
    }
    received = 1;
}
