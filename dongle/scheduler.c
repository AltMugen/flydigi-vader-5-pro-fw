/* The interrupt and main loop share the pending command table. The response
 * selector and the USB output handler are built together so both address
 * the same table from its base. */
#include <stdlib.h>
#include <string.h>
#include "timer.h"
#include "feedback.h"
#include "gpio.h"
#include "receiver.h"
#include "scheduler.h"
#include "legacy.h"
#include "axes.h"
#include "report_cache.h"
#include "test_mode.h"

LegacyInput controller_state;

/* Select the USB OUT format after inspecting the two prefix bytes. */
union {
    u8 bytes[36];
    XOutput motors;
    ModeRequest mode;
    DiagnosticReport diagnostic;
    Report report;
} host_frame;

InputBuffer input_buffer;
u8 secondary[REPLY_CAPACITY];

Pending pending[PENDING_SLOTS] = {{.length = 0}};
u8 last_gamepad[XINPUT_SIZE] = {0};

static void expire_pending(void)
{
    for (int i = 0; i < PENDING_SLOTS; ++i)
        if (pending[i].status.active && clock_time_exceed(pending[i].status.start, RETRY_TIMEOUT_US))
            pending[i].status.active = 0;
}

static void select_response(u8 kind)
{
    if (sent_kind == REPLY_TIMED) {
        next_kind = kind;
        next_command_slot = NO_SLOT;
        next_command_token = 0;
        next_available = kind != REPLY_NONE && kind != REPLY_TIMED;
    } else {
        next_kind = REPLY_NONE;
        next_command_slot = NO_SLOT;
        next_command_token = 0;
        next_available = 0;
        sent_kind = kind;
        last_sent_sequence = sequence;
        sent_command_slot = NO_SLOT;
        sent_token = 0;
    }
}

void set_axes(u16 *src, s16 *dst, unsigned mode, unsigned sample)
{
    int index = mode;
    if (!AXIS_MODE_VALID(mode))
        index = AXIS_MODE_DEFAULT;
    unsigned mask = axis_table[index].mask;
    int limit = axis_table[index].limit;
    for (int i = 0; i < 4; i++) {
        s16 raw = src[i];
        s16 value = abs(raw) & mask;
        dst[i] = raw > 0 ? value : -value;
        if (dst[i] >= limit)
            dst[i] = 32767;
        else if (dst[i] <= -limit)
            dst[i] = -32768;
        else
            dst[i] += (sample & 1) == 0 ? 1 : -1;
    }
}

void stage_input(void)
{
    stage_desktop(&desktop_held, &desktop_reported, &desktop_input, &desktop_dirty_mask);
    desktop_dirty_mask &= ~matched_groups(dirty_groups, &desktop_held, &desktop_input);
}

void init_queues(void)
{
    queue_reset(&radio_tx_queue);
    queue_reset(&usb_reply_queue);
}

void tick_input(void)
{
    if (input_expiry_ticks && !--input_expiry_ticks)
        last_radio_length = 0;
    if (secondary_delay && !--secondary_delay) {
        memset(secondary, 0, sizeof secondary);
    }
}

/* Both stock timer callbacks return immediately. */
void tick_timeout(void) {}
void link_timeout(void) {}

static inline u8 active_count(void)
{
    u8 count = 0;
    for (int i = 0; i < PENDING_SLOTS; i++)
        if (pending[i].status.active)
            ++count;
    return count;
}

static inline u8 retry_candidate(void)
{
    u8 best = NO_SLOT;
    /* Prefer fewer attempts, then the oldest request at that count. */
    u8 n = active_count();
    if (n > PENDING_SLOTS)
        n = PENDING_SLOTS;
    unsigned limit = retry_limit[n];
    u32 now = clock_time(), age = 0;
    if (!limit)
        return NO_SLOT;
    for (u8 i = 0; i < PENDING_SLOTS; i++) {
        Pending *item = &pending[i];
        if (!item->status.active || item->status.attempts >= limit)
            continue;
        u32 elapsed = now - item->status.start;
        if (best == NO_SLOT || item->status.attempts < pending[best].status.attempts ||
            (item->status.attempts == pending[best].status.attempts && elapsed > age)) {
            best = i;
            age = elapsed;
        }
    }
    return best;
}

static inline u8 select_pending_slot(void)
{
    u8 best = NO_SLOT;
    for (;;) {
        /* Retiring an exhausted slot changes the limit for the remaining requests. */
        expire_pending();
        if (!active_count())
            break;
        u8 changed = 0;
        for (int i = 0; i < PENDING_SLOTS; i++) {
            if (pending[i].status.active && pending[i].status.attempts >= MAX_ATTEMPTS) {
                pending[i].status.active = 0;
                changed = 1;
            }
        }
        if (changed)
            continue;
        best = retry_candidate();
        break;
    }
    return best;
}

void schedule_response(void)
{
    u8 best = select_pending_slot();
    if (best == NO_SLOT) {
        Command *cmd = queue_front(&radio_tx_queue);
        if (cmd) {
            select_response(REPLY_QUEUED);
            prepare_reply(cmd->data, cmd->length);
        } else if (!special_packet_ready) {
            select_response(REPLY_SHORT);
            prepare_reply(NULL, 0);
        } else {
            select_response(REPLY_SPECIAL);
            prepare_reply(special_packet.bytes, special_output_length);
            special_packet_ready = 0;
        }
    } else {
        u8 token = pending[best].status.token;
        next_kind = REPLY_TIMED;
        next_command_slot = best;
        next_command_token = token;
        next_available = 0;
        prepare_reply(pending[best].bytes, pending[best].length);
    }
}

/* Desktop report comparison and endpoint rotation. */
int report_changed(const u8 *report, u8 n)
{
    return update_report_cache(&last_radio_length, report, n);
}

void desktop_timer(void)
{
    if (usb_enabled != USB_ACTIVE)
        return;
    if (!desktop_empty(&desktop_held) && last_desktop_tick &&
        clock_time_exceed(last_desktop_tick, 200000)) {
        clear_desktop(&desktop_held);
        desktop_idle_frames = 0;
        stage_input();
    }
    if (!desktop_dirty_mask)
        return;
    int pos = next_desktop;
    for (u8 i = 0; i < DESKTOP_SLOTS; i++, pos++) {
        u8 index = pos & (DESKTOP_SLOTS - 1);
        u8 group = group_masks[index];
        if (!(desktop_dirty_mask & group))
            continue;
        dirty_groups |= group;
        if (!send_hid_slot(index)) {
            dirty_groups &= ~group;
            return;
        }
        record_desktop(index, &desktop_input, &desktop_reported);
        desktop_dirty_mask &= ~group;
        next_desktop = (index + 1) & (DESKTOP_SLOTS - 1);
        dirty_groups &= ~group;
        return;
    }
}

const u8 group_masks[DESKTOP_SLOTS] = DESKTOP_GROUPS;

/* Host feedback and radio test mode. */
enum { RUMBLE_BYTES = sizeof(RumbleCommand), RUMBLE_ONCE_A = 0xaa, RUMBLE_ONCE_B = 0xbb };

void service_repeat(void)
{
    if (!repeat_tick_elapsed(&repeat_tick))
        return;
    if (!remaining_repeats || ++rumble_counter < REPEAT_TICKS)
        return;
    rumble_counter = 0;
    /* Finite repeats are consumed even when the queue is busy. */
    if (remaining_repeats != REPEAT_CONTINUOUS)
        --remaining_repeats;
    if (!queue_size(&radio_tx_queue))
        queue_command(&radio_tx_queue, repeat_data.bytes, repeat_length);
}

void queue_output(u8 enabled)
{
    if (enabled)
        queue_command(&radio_tx_queue, output_data.bytes, output_frame_length);
}

/* The caller has checked that the queue is nonempty. Only a motor
 * command at the front may be replaced in place. */
static inline Command *front_output(void)
{
    Command *cmd = queue_front(&radio_tx_queue);
    return cmd->data[offsetof(Report, command)] == CMD_OUTPUT ? cmd : NULL;
}

static inline u8 cache_rumble(void)
{
    const RumbleCommand *cmd = &output_data.rumble;
    if (!cmd->low_frequency && !cmd->high_frequency)
        remaining_repeats = STOP_REPEATS;
    else
        remaining_repeats = REPEAT_CONTINUOUS;
    repeat_length = RUMBLE_BYTES;
    memcpy(repeat_data.bytes, output_data.bytes, RUMBLE_BYTES);

    if (!queue_size(&radio_tx_queue))
        return 1;
    Command *first = front_output();
    if (!first)
        return 1;
    memcpy(first->data, output_data.bytes, output_frame_length);
    return 0;
}

/* Return one when the caller must enqueue a separate command. */
u8 rumble(u8 left, u8 right, u8 extra0, u8 extra1, u8 extra2)
{
    RumbleCommand *cmd = &output_data.rumble;
    output_frame_length = RUMBLE_BYTES;
    cmd->sync[0] = SYNC_FIRST;
    cmd->sync[1] = SYNC_SECOND;
    cmd->command = CMD_OUTPUT;
    cmd->low_frequency = left;
    cmd->high_frequency = right;
    cmd->extra[0] = extra0;
    cmd->extra[1] = extra1;
    cmd->extra[2] = extra2;
    cmd->trailer[0] = 0;
    cmd->trailer[1] = 0;

    /* AA/AA and BB/BB bypass both the repeat cache and queue replacement.
     * Keeping default first preserves TC32's branch order in the factory image. */
    switch (cmd->low_frequency) {
        default:
            if (cmd->high_frequency != RUMBLE_ONCE_B || cmd->low_frequency != RUMBLE_ONCE_B)
                break;
            return 1;
        case RUMBLE_ONCE_A:
            if (cmd->high_frequency != RUMBLE_ONCE_A)
                break;
            return 1;
    }
    return cache_rumble();
}

void report_mode(const ModeRequest *request, u8 n)
{
    (void)n;
    reply_test_mode(request);
}

void usb_changed(u8 status)
{
    if (last_host_status == 0 && status == USB_ACTIVE) {
        RumbleCommand *initial = &repeat_data.rumble;
        repeat_length = RUMBLE_BYTES;
        initial->sync[0] = SYNC_FIRST;
        initial->sync[1] = SYNC_SECOND;
        initial->command = CMD_OUTPUT;
        initial->low_frequency = 0x30;
        initial->high_frequency = 0x30;
        const size_t offset = offsetof(RumbleCommand, extra);
        memset(repeat_data.bytes + offset, 0, sizeof *initial - offset);
        remaining_repeats = 254;
        if (queue_size(&radio_tx_queue)) {
            Command *cmd = front_output();
            if (cmd) {
                memcpy(cmd->data, repeat_data.bytes, repeat_length);
                initial->low_frequency = 0;
                initial->high_frequency = 0;
                return;
            }
        }
    }
    last_host_status = status;
}

/* Input cache, motion detection and USB service. */
void init_input_state(void)
{
    reset_legacy_input(&controller_state, default_input_mode);
}

enum { MOTION_INTERVAL_US = 1000, MOTION_REPEAT_STEPS = 200, MOTION_THRESHOLD = 100 };

/* Keep the cache in Y/X order and the USB bytes in X/Y order. */
static inline void put_axes(const s16 *a)
{
    u8 *axes = input_buffer.raw + offsetof(XReport, axes);
    put_le16(axes, a[1]);
    put_le16(axes + 2, a[0]);
    put_le16(axes + 4, a[3]);
    put_le16(axes + 6, a[2]);
}

void service_motion(void)
{
    s16 axes[4] = {0};
    u8 phase = motion_state;
    if (phase == MOTION_IDLE)
        return;
    if (phase == MOTION_WAIT) {
        if (clock_time_exceed(motion_tick, MOTION_INTERVAL_US)) {
            motion_first_tick = motion_tick;
            set_axes(stick_positions.values, axes, axis_filter_mode, 1);
            put_axes(axes);
            send_xinput(input_buffer.raw, XINPUT_SIZE);
            motion_state = MOTION_REPEAT;
            motion_step_tick = clock_time();
            motion_step_count = 0;
        }
    } else if (clock_time_exceed(motion_step_tick, MOTION_INTERVAL_US)) {
        set_axes(stick_positions.values, axes, axis_filter_mode, motion_step_count);
        put_axes(axes);
        if (phase == MOTION_REPEAT) {
            send_xinput(input_buffer.raw, XINPUT_SIZE);
            motion_step_tick = clock_time();
            if (++motion_step_count >= MOTION_REPEAT_STEPS) {
                motion_step_count = 0;
                if (motion_state)
                    motion_state = MOTION_IDLE;
            }
        }
    }
}

void reset_motion(void)
{
    memset(&previous_axes, 0, sizeof previous_axes);
    memset(&stick_positions, 0, sizeof stick_positions);
    motion_state = MOTION_IDLE;
    motion_tick = 0;
}

static inline void service_ep3(void)
{
    if (version_reply_needed) {
        memset(&version_buffer, 0, sizeof version_buffer);
        fill_version_reply(&version_buffer, VERSION_RECEIVER, RECEIVER_VERSION_LO, RECEIVER_VERSION_HI);
        send_controller((const u8 *)&version_buffer, sizeof version_buffer);
        version_reply_needed = 0;
    }
    if (queue_size(&usb_reply_queue)) {
        Command *cmd = queue_front(&usb_reply_queue);
        if (cmd->length > REPORT_SIZE)
            cmd->length = REPORT_SIZE;
        u8 report[REPLY_CAPACITY] = {0};
        memcpy(report, cmd->data, cmd->length);
        if (send_controller(report, cmd->length) == 1)
            queue_pop(&usb_reply_queue);
    } else if (ef_ready) {
        /* A busy endpoint still consumes the pending report in this release. */
        send_controller(ef_data, REPORT_SIZE);
        ef_ready = 0;
    }
}

/* Compare unsigned coordinates, including across a sign change. */
static inline void track_motion(void)
{
    const u8 *axis = input_buffer.xinput + offsetof(XReport, axes);
    stick_positions.lx = get_le16(axis);
    stick_positions.ly = get_le16(axis + 2);
    stick_positions.rx = get_le16(axis + 4);
    stick_positions.ry = get_le16(axis + 6);
    motion_state = MOTION_IDLE;
    for (int i = 0; i < 4; i++) {
        if (previous_axes.values[i] != stick_positions.values[i] &&
            abs(previous_axes.values[i] - stick_positions.values[i]) > MOTION_THRESHOLD) {
            previous_axes = stick_positions;
            motion_state = MOTION_WAIT;
            motion_tick = clock_time();
            break;
        }
    }
}

static inline void service_gamepad(void)
{
    /* TC32 generates different packed loads through input_buffer.pad. */
    XReport *pad = (XReport *)input_buffer.xinput;
    filter_axes(pad->axes, axis_filter_mode);
    int ok = send_xinput(input_buffer.xinput, XINPUT_SIZE);
    if (ok == 1) {
        if (receiver_config.report_stats == REPORT_STATS_RUNNING)
            count_report(REPORT_SENT);
    } else if (receiver_config.report_stats == REPORT_STATS_RUNNING)
        count_report(REPORT_BUSY);
    input_ready = 0;
    track_motion();
}

void service_input(void)
{
    if (usb_enabled != USB_ACTIVE)
        return;
    service_ep3();
    if (input_ready)
        service_gamepad();
    if (clock_time_exceed(desktop_timer_tick, 1000)) {
        desktop_timer_tick = clock_time();
        desktop_timer();
    }
}

/* USB output packets and timed commands. */
void reconnect(void)
{
    usb_dp_pullup_en(0);
    sleep_us(100000);
    usb_dp_pullup_en(1);
}

void handle_rumble(void)
{
    if (!usb_report_len)
        return;
    const XOutput *motors = &host_frame.motors;
    u8 result = 0;
    if (!motors->id && motors->length == XINPUT_OUTPUT_SIZE) {
        /* AB BA, BA AB, AB BA arm a reconnect on the next XInput report. */
        if (!reconnect_state) {
            if (motors->low_frequency == 0xab && motors->high_frequency == 0xba) {
                reconnect_state = 1;
                return;
            }
        } else if (reconnect_state == 1) {
            if (motors->low_frequency == 0xba && motors->high_frequency == 0xab) {
                reconnect_state = 2;
                return;
            }
            reconnect_state = 0;
        } else if (reconnect_state == 2) {
            if (motors->low_frequency == 0xab && motors->high_frequency == 0xba) {
                reconnect_state = 3;
                return;
            }
            reconnect_state = 0;
        } else if (reconnect_state == 3) {
            reconnect_state = 0;
            reconnect();
            return;
        }
        result = rumble(motors->low_frequency, motors->high_frequency, 0, 0, 0);
    }
    queue_output(result);
}

static inline int free_slot(void)
{
    for (u8 i = 0; i < PENDING_SLOTS; ++i)
        if (!pending[i].status.active)
            return i;
    return -1;
}

static inline u8 oldest_pending_slot(void)
{
    u8 best = NO_SLOT;
    u32 now = clock_time(), oldest = 0;
    for (u8 i = 0; i < PENDING_SLOTS; ++i) {
        if (!pending[i].status.active)
            continue;
        u32 age = now - pending[i].status.start;
        if (best == NO_SLOT || age > oldest) {
            oldest = age;
            best = i;
        }
    }
    return best;
}

static inline void save_pending(u8 n)
{
    expire_pending();
    int index = free_slot();
    /* Replace the oldest request if all four slots are in use. */
    if (index < 0) {
        u8 best = oldest_pending_slot();
        if (best == NO_SLOT)
            return;
        index = best;
        if ((u8)index < PENDING_SLOTS && pending[index].status.active)
            pending[index].status.active = 0;
    }
    Pending *item = &pending[index];
    u32 now = clock_time();
    ++item->status.token;
    item->status.active = 1;
    item->status.attempts = 0;
    item->status.start = now;
    item->status.deadline = now + RETRY_TIMEOUT_US * CLOCK_16M_SYS_TIMER_CLK_1US;
    item->length = n;
    memcpy(item->bytes, output_data.bytes, n);
}

void handle_output(const u8 *src, u32 len)
{
    u8 n = len;
    usb_report_len = n;
    memcpy(host_frame.bytes, src, n);
    if (host_frame.bytes[0] == SYNC_FIRST && host_frame.bytes[1] == SYNC_SECOND) {
        u8 cmd = host_frame.report.command;
        if (cmd == CMD_CHANNEL_REPORT) {
            if (host_frame.diagnostic.operation == DIAG_START) {
                memset(channel_stats_report.bytes, 0, sizeof channel_stats_report);
                channel_samples = 0;
                channel_report_tick = clock_time();
                receiver_config.channel_stats = 1;
            } else if (host_frame.diagnostic.operation == DIAG_STOP) {
                memset(channel_stats_report.bytes, 0, sizeof channel_stats_report);
                channel_samples = 0;
                channel_report_tick = 0;
                receiver_config.channel_stats = 0;
            }
        } else if (cmd == CMD_MODE)
            report_mode(&host_frame.mode, n);
        else if (cmd == CMD_VERSION)
            version_reply_needed = 1;
        else {
            if (cmd == CMD_PACKET_COUNTS) {
                if (host_frame.diagnostic.operation == DIAG_STOP)
                    receiver_config.packet_counts = PACKET_COUNTS_OFF;
            }
            memcpy(output_data.bytes, host_frame.bytes, n);
            output_frame_length = n + RF_TRAILER_SIZE;
            if (cmd == CMD_SPECIAL) {
                if (output_frame_length <= MAX_OUTPUT_LENGTH) {
                    memcpy(special_packet.bytes, output_data.bytes, output_frame_length);
                    special_output_length = output_frame_length;
                    special_packet_ready = 1;
                }
            } else if (cmd == CMD_OUTPUT_TIMED) {
                if (output_frame_length <= MAX_OUTPUT_LENGTH)
                    save_pending(output_frame_length);
            } else
                queue_output(1);
        }
    } else if (!host_frame.bytes[0] && host_frame.bytes[1] == XINPUT_OUTPUT_SIZE)
        handle_rumble();
}
