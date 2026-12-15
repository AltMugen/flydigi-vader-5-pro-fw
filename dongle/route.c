#include <string.h>
#include "timer.h"
#include "receiver.h"
#include "scheduler.h"
#include "reports.h"

enum { RESYNC_LIMIT = 5000, REPORT_HOLD_TICKS = 900 };

static XReport last_gamepad = {.len = 0};

static inline int same_timed_reply(void)
{
    return next_kind == REPLY_TIMED && sent_kind == REPLY_TIMED &&
           next_command_slot == sent_command_slot && next_command_token == sent_token;
}

static inline void acknowledge(u8 seq)
{
    if (seq != sequence) {
        if (++seq_error_streak >= RESYNC_LIMIT) {
            seq_error_streak = 0;
            sequence = seq;
            Queue *queue = sent_kind == REPLY_QUEUED ? &radio_tx_queue : NULL;
            if (queue && queue_size(queue))
                queue_pop(queue);
            sent_kind = REPLY_NONE;
            sent_command_slot = NO_SLOT;
        }
        return;
    }
    seq_error_streak = 0;
    if (sequence == 255)
        sequence = 0;
    else
        ++sequence;
    /* Preserve the extra volatile reads. Only the slot and token checks
     * below retire an acknowledged reply. */
    if (next_kind == REPLY_TIMED)
        (void)same_timed_reply();
    ReplyKind kind = sent_kind;
    switch (kind) {
        case REPLY_QUEUED: {
            if (!queue_size(&radio_tx_queue))
                break;
            Command *cmd = queue_front(&radio_tx_queue);
            if (cmd->repeats) {
                if (--cmd->repeats) {
                    last_sent_sequence = sequence;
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
            if (next_kind == REPLY_TIMED && ack_slot == next_command_slot && token == next_command_token) {
                next_kind = REPLY_SHORT;
                next_command_slot = NO_SLOT;
                next_command_token = 0;
                next_available = 1;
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
    const size_t channel = offsetof(DiagnosticReport, samples[i].channel);
    const size_t strength = offsetof(DiagnosticReport, samples[i].rssi);
    if (!channel_stats_report.bytes[channel]) {
        channel_stats_report.bytes[channel] = channel_info(CHANNEL_NUMBER);
        channel_stats_report.bytes[strength] = get_rssi();
        if (++channel_samples >= CHANNEL_COUNT) {
            channel_stats_report.sync[0] = SYNC_FIRST;
            channel_stats_report.sync[1] = SYNC_SECOND;
            channel_stats_report.command = CMD_CHANNEL_REPORT;
            channel_stats_report.type = DIAG_SAMPLE;
            channel_stats_report.operation = 0;
            if (clock_time_exceed(channel_report_tick, 100000)) {
                channel_report_tick = clock_time();
                send_controller(channel_stats_report.bytes, sizeof channel_stats_report);
            }
            channel_samples = 0;
            memset(channel_stats_report.bytes, 0, sizeof channel_stats_report);
        }
    }
}

static inline void process_input(u8 *p, u8 n)
{
    FullInput *input = (FullInput *)(p + offsetof(Report, input));
    u8 groups = input->groups;
    if (groups & GROUP_GAMEPAD) {
        motion_state = MOTION_IDLE;
        if (receiver_config.report_stats == REPORT_STATS_RUNNING)
            count_report(REPORT_RECEIVED);
        XReport report = {.len = sizeof report};
        memcpy(&report.buttons_lo, p + offsetof(Report, input.buttons), sizeof input->buttons);
        /* Triggers and four stick axes are contiguous in both formats. */
        enum { ANALOG_BYTES = offsetof(XReport, tail) - offsetof(XReport, lt) };
        memcpy(&report.lt, p + offsetof(Report, input.lt), ANALOG_BYTES);
        if (memcmp(&last_gamepad, &report, sizeof report)) {
            last_gamepad = report;
            memcpy(input_buffer.xinput, &report, report.len);
            input_ready = 1;
        }
    }
    enum { SYSTEM_HIGH = offsetof(Report, input.system.high) };
    u8 high = n > SYSTEM_HIGH ? p[SYSTEM_HIGH] : 0;
    if (groups & GROUP_DESKTOP) {
        desktop_idle_frames = 0;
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
        if (++desktop_idle_frames >= 2) {
            clear_desktop(&desktop_held);
            desktop_idle_frames = 0;
            stage_input();
        }
    } else
        desktop_idle_frames = 0;
}

static inline void forward_packet_counts(const DiagnosticReport *request, u8 n)
{
    if (request->type == DIAG_CONTROL && request->operation == DIAG_RESET) {
        if (receiver_config.packet_counts != PACKET_COUNTS_RUNNING) {
            receiver_config.packet_counts = PACKET_COUNTS_RUNNING;
            reset_stats();
        }
        return;
    }
    /* Include this frame in the reported total before entering REPORTED. */
    u8 report[REPORT_SIZE] = {0};
    const u16 *counts = get_stats();
    const volatile u8 *rx = (const volatile u8 *)&counts[PACKETS_RECEIVED];
    const u8 *tx = (const u8 *)&counts[PACKETS_SENT];
    memcpy(report, request, n);
    /* The radio handler samples the low byte again when carrying into the high byte. */
    report[COUNT_RECEIVER_RX] = rx[0] + 1;
    u16 received = rx[0];
    received |= rx[1] << 8;
    report[COUNT_RECEIVER_RX + 1] = (received + 1) >> 8;
    report[COUNT_RECEIVER_TX] = tx[0];
    report[COUNT_RECEIVER_TX + 1] = tx[1];
    send_controller(report, sizeof report);
    if (receiver_config.packet_counts == PACKET_COUNTS_RUNNING)
        receiver_config.packet_counts = PACKET_COUNTS_REPORTED;
}

static inline u8 report_command(const u8 *p)
{
    return p[offsetof(Report, command)];
}

static inline Report *device_info_reply(u8 *p)
{
    return report_command(p) == CMD_DEVICE_INFO ? (Report *)p : NULL;
}

static inline void queue_reply(u8 *p, u8 n)
{
    /* The device info reply carries the high byte first. */
    Report *reply = device_info_reply(p);
    if (reply) {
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
        const Report *report = (const Report *)p;
        if (report_command(p) == CMD_INPUT && report->type == INPUT_AXIS_MODE) {
            axis_filter_mode = report->value;
            return;
        }
        if (report_command(p) != CMD_EF &&
            !(report_command(p) == CMD_INPUT && report->type == INPUT_FULL)) {
            if (!report_changed(p, n - RF_TRAILER_SIZE))
                return;
            input_expiry_ticks = REPORT_HOLD_TICKS;
        }
        if (report_command(p) == CMD_EF) {
            /* Preserve the original copy length and single shared EF buffer. */
            memcpy(ef_data, p, n);
            ef_ready = 1;
        } else if (report_command(p) == CMD_INPUT && report->type == INPUT_FULL) {
            process_input(p, n);
        } else if (report_command(p) == CMD_PACKET_COUNTS) {
            forward_packet_counts((const DiagnosticReport *)p, n);
            return;
        } else {
            queue_reply(p, n);
        }
    } else if (!p[0] && p[1] == XINPUT_SIZE) {
        motion_state = MOTION_IDLE;
        if (receiver_config.report_stats == REPORT_STATS_RUNNING)
            count_report(REPORT_RECEIVED);
        raw_size = n;
        if (!memcmp(raw_cache, p, sizeof raw_cache))
            return;
        memcpy(raw_cache, p, sizeof raw_cache);
        memcpy(input_buffer.raw, p, n);
        input_ready = 1;
    }
    received = 1;
}
