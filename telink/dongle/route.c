/* Sort the reports in a received frame by their destination. */
#include <string.h>
#include "timer.h"
#include "settings.h"
#include "parse.h"
#include "route.h"
#include "status.h"
#include "input.h"
#include "scheduler.h"
#include "desktop.h"
#include "usb_device.h"

enum {
    REPORT_HOLD_TICKS = 900,
    CHANNEL_REPORT_INTERVAL_US = 100 * 1000,
    /* Frames without desktop input before held keys are released. */
    DESKTOP_IDLE_FRAMES = 2,
    /* A body this short carries link bytes only. */
    LINK_ONLY_BYTES = 4
};

/* parse_frame limits n to the packet body. These copies rely on it. */
STATIC_ASSERT(route_buffers, sizeof dinput_data >= sizeof(((Packet *)0)->body) &&
                                 sizeof(InputBuffer) >= sizeof(((Packet *)0)->body) &&
                                 REPORT_SIZE + RF_TRAILER_SIZE == sizeof(((Packet *)0)->body));

static XReport last_gamepad;
static u8 raw_cache[XINPUT_SIZE];
u8 channel_samples;
DiagnosticReport channel_stats_report;
u32 channel_report_tick;

static inline void sample_channel(void)
{
    unsigned i = channel_info(CHANNEL_INDEX);
    ChannelSample *sample = &channel_stats_report.samples[i];
    if (!sample->channel) {
        sample->channel = channel_info(CHANNEL_NUMBER);
        sample->rssi = get_rssi();
        if (++channel_samples >= CHANNEL_COUNT) {
            channel_stats_report.sync[0] = SYNC_FIRST;
            channel_stats_report.sync[1] = SYNC_SECOND;
            channel_stats_report.command = CMD_CHANNEL_REPORT;
            channel_stats_report.type = DIAG_SAMPLE;
            channel_stats_report.operation = 0;
            if (clock_time_exceed(channel_report_tick, CHANNEL_REPORT_INTERVAL_US)) {
                channel_report_tick = clock_time();
                send_controller(channel_stats_report.bytes, sizeof channel_stats_report);
            }
            channel_samples = 0;
            memset(channel_stats_report.bytes, 0, sizeof channel_stats_report);
        }
    }
}

static void process_input(const Report *report)
{
    const FullInput *input = &report->input;
    u8 groups = input->groups;
    if (groups & GROUP_GAMEPAD) {
        motion_state = MOTION_IDLE;
        if (receiver_config.report_stats == REPORT_STATS_RUNNING)
            count_report(REPORT_RECEIVED);
        XReport pad = xinput_report(input);
        if (memcmp(&last_gamepad, &pad, sizeof pad) != 0) {
            last_gamepad = pad;
            input_buffer.pad = pad;
            input_ready = 1;
        }
    }
    if (groups & GROUP_DESKTOP) {
        desktop_idle_frames = 0;
        last_desktop_tick = clock_time();
        merge_desktop(groups & GROUP_DESKTOP, input, input->system.high, &desktop_held);
        stage_input();
        u8 scroll = input->extra >> 8;
        if ((groups & MOUSE) && (input->dx || input->dy || scroll)) {
            desktop_input.dx = input->dx;
            desktop_input.dy = input->dy;
            desktop_input.mouse = desktop_held.mouse;
            wheel = (s8)scroll;
            desktop_dirty_mask |= MOUSE;
        }
    } else if (!desktop_empty(&desktop_held)) {
        if (++desktop_idle_frames >= DESKTOP_IDLE_FRAMES) {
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
            tx_rx_counts = (PacketCounts){.sent = 0, .received = 0};
        }
        return;
    }
    /* Include this frame in the reported total before entering REPORTED. */
    DiagnosticReport report = {{0}};
    /* The radio frame includes a trailer beyond the diagnostic report. */
    memcpy(report.bytes, request->bytes, n < sizeof report ? n : sizeof report);
    report.packets.receiver_rx = counter_bytes(tx_rx_counts.received + 1);
    report.packets.receiver_tx = counter_bytes(tx_rx_counts.sent);
    send_controller(report.bytes, sizeof report);
    if (receiver_config.packet_counts == PACKET_COUNTS_RUNNING)
        receiver_config.packet_counts = PACKET_COUNTS_REPORTED;
}

static void queue_reply(u8 *p, u8 n)
{
    Report *reply = (Report *)p;
    if (reply->command == CMD_DEVICE_INFO) {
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
    acknowledge_response(p[n - RF_TRAILER_SIZE]);
    if (n <= LINK_ONLY_BYTES)
        return;
    if (receiver_config.channel_stats)
        sample_channel();
    if (p[0] == SYNC_FIRST && p[1] == SYNC_SECOND) {
        const Report *report = (const Report *)p;
        /* EE and EF have fixed layouts. Neither the radio trailer nor
         * bytes left in a DMA slot are part of a truncated report. */
        if ((report->command == CMD_INPUT || report->command == CMD_DINPUT) &&
            n < REPORT_SIZE + RF_TRAILER_SIZE)
            return;
        if (report->command == CMD_INPUT && report->type == INPUT_STICK_BITS) {
            stick_resolution = report->value;
            return;
        }
        if (report->command != CMD_DINPUT &&
            !(report->command == CMD_INPUT && report->type == INPUT_FULL)) {
            if (!report_changed(p, n - RF_TRAILER_SIZE))
                return;
            input_expiry_ticks = REPORT_HOLD_TICKS;
        }
        if (report->command == CMD_DINPUT) {
            /* The trailer travels with the report in the one EF buffer. */
            memcpy(dinput_data, p, n);
            dinput_ready = 1;
        } else if (report->command == CMD_INPUT && report->type == INPUT_FULL) {
            process_input(report);
        } else if (report->command == CMD_PACKET_COUNTS) {
            forward_packet_counts((const DiagnosticReport *)p, n);
            return;
        } else {
            queue_reply(p, n);
        }
    } else if (!p[0] && p[1] == XINPUT_SIZE && n >= XINPUT_SIZE + RF_TRAILER_SIZE) {
        motion_state = MOTION_IDLE;
        if (receiver_config.report_stats == REPORT_STATS_RUNNING)
            count_report(REPORT_RECEIVED);
        if (!memcmp(raw_cache, p, sizeof raw_cache))
            return;
        memcpy(raw_cache, p, sizeof raw_cache);
        memcpy(input_buffer.raw, p, n);
        input_ready = 1;
    }
}
