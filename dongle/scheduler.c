/* The interrupt and main loop share the pending command table. The response
 * selector and the USB output handler are built together so both address
 * the same table from its base. */
#include <stdlib.h>
#include <string.h>
#include "timer.h"
#include "gpio.h"
#include "receiver.h"
#include "legacy.h"

LegacyInput controller_state _attribute_aligned_(4);
u8 reserved_after_input[24];
u8 host_data[36];

Pending pending[PENDING_SLOTS] = {{.length = 0}};

_attribute_ram_code_sec_ void stage_response(void)
{
    if (next_kind && (next_kind == REPLY_TIMED || (next_ready && sent_kind != REPLY_TIMED))) {
        staged_kind = next_kind;
        staged_sequence = sequence;
        staged_slot = next_slot;
        staged_token = next_token;
        staged_ready = next_ready;
        staged = 1;
    }
}

_attribute_ram_code_sec_ void commit_response(void)
{
    if (!staged)
        return;
    sent_kind = staged_kind;
    sent_sequence = staged_sequence;
    sent_slot = staged_slot;
    sent_token = staged_token;
    staged = 0;
    if (sent_kind == REPLY_TIMED) {
        if (sent_slot < PENDING_SLOTS && pending[sent_slot].status.active &&
            pending[sent_slot].status.token == sent_token) {
            ++pending[sent_slot].status.attempts;
            /* The interrupt path reads the volatile slot again after the increment. */
            (void)sent_slot;
        } else {
            sent_kind = REPLY_NONE;
            sent_slot = NO_SLOT;
        }
    } else if (staged_ready) {
        next_kind = REPLY_NONE;
        next_slot = NO_SLOT;
        next_token = 0;
        next_ready = 0;
    }
    staged_kind = REPLY_NONE;
    staged_slot = NO_SLOT;
    staged_token = 0;
    staged_ready = 0;
}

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
        next_slot = NO_SLOT;
        next_token = 0;
        next_ready = kind != REPLY_NONE && kind != REPLY_TIMED;
    } else {
        next_kind = REPLY_NONE;
        next_slot = NO_SLOT;
        next_token = 0;
        next_ready = 0;
        sent_kind = kind;
        sent_sequence = sequence;
        sent_slot = NO_SLOT;
        sent_token = 0;
    }
}

void set_axes(u16 *src, s16 *dst, unsigned mode, unsigned step)
{
    int index = 2;
    if ((u8)(mode - 1) < 5)
        index = mode;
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
            dst[i] += (step & 1) == 0 ? 1 : -1;
    }
}

void stage_input(void)
{
    stage_desktop(&desktop_held, &desktop_reported, &desktop_input, &desktop_dirty_mask);
    desktop_dirty_mask &= ~matched_groups(dirty_groups, &desktop_held, &desktop_input);
}

void init_queues(void)
{
    queue_reset(&radio_command_queue);
    queue_reset(&uart_reply_queue);
}

void tick_input(void)
{
    if (report_delay && !--report_delay)
        last_report_length = 0;
    if (secondary_timer && !--secondary_timer) {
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

void schedule_response(void)
{
    u8 best = NO_SLOT;
    for (;;) {
        u8 changed;
        expire_pending();
        if (!active_count())
            break;
        changed = 0;
        for (int i = 0; i < PENDING_SLOTS; i++) {
            if (pending[i].status.active && pending[i].status.attempts >= MAX_ATTEMPTS) {
                pending[i].status.active = 0;
                changed = 1;
            }
        }
        if (changed)
            continue;
        /* Prefer fewer attempts, then the oldest request at that count. */
        u8 n = active_count();
        if (n > PENDING_SLOTS)
            n = PENDING_SLOTS;
        unsigned limit = retry_limit[n];
        u32 now = clock_time(), age = 0;
        if (limit) {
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
        }
        break;
    }
    if (best == NO_SLOT) {
        Command *cmd = queue_front(&radio_command_queue);
        if (cmd) {
            select_response(REPLY_QUEUED);
            prepare_reply(cmd->data, cmd->length);
        } else if (!special_pending) {
            select_response(REPLY_SHORT);
            prepare_reply(NULL, 0);
        } else {
            select_response(REPLY_SPECIAL);
            prepare_reply(special, special_length);
            special_pending = 0;
        }
    } else {
        u8 token = pending[best].status.token;
        next_kind = REPLY_TIMED;
        next_slot = best;
        next_token = token;
        next_ready = 0;
        prepare_reply(pending[best].bytes, pending[best].length);
    }
}

/* Desktop report comparison and endpoint rotation. */
int report_changed(const u8 *report, u8 n)
{
    if (n != last_report_length) {
        last_report_length = n;
        for (u8 i = 0; i < n; i++)
            last_radio_report[i] = report[i];
        return 1;
    }

    /* The equal-length path also stores the length before comparing bytes. */
    last_report_length = n;
    int changed = 0;
    for (u8 i = 0; i < n; i++) {
        if (report[i] != last_radio_report[i]) {
            last_radio_report[i] = report[i];
            changed = 1;
        }
    }
    return changed;
}

void desktop_timer(void)
{
    if (usb_enabled != 1)
        return;
    if (!desktop_empty(&desktop_held) && last_desktop_tick &&
        clock_time_exceed(last_desktop_tick, 200000)) {
        clear_desktop(&desktop_held);
        idle_reports = 0;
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
        int ok;
        switch (index) {
            case SLOT_KEYBOARD: {
                u8 keys[USB_KEY_COUNT] = {0};
                for (unsigned key = 0; key < sizeof desktop_input.key; key++)
                    keys[key] = desktop_input.key[key];
                ok = send_keyboard(desktop_input.mods, keys);
                break;
            }
            case SLOT_CONSUMER:
                ok = send_consumer(desktop_input.consumer);
                break;
            case SLOT_SYSTEM:
                ok = send_system(desktop_input.system.bits);
                break;
            default:
                ok = send_mouse(desktop_input.mouse, desktop_input.dx, desktop_input.dy, wheel);
                if (ok)
                    wheel = 0;
        }
        if (!ok) {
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

const u8 group_masks[DESKTOP_SLOTS] = {MOUSE, KEYBOARD, CONSUMER, SYSTEM};
const AxisMode axis_table[6] = {{0xffc0, 0x7fc0}, {0xff00, 0x7f00}, {0xffc0, 0x7fc0},
                                {0xfff0, 0x7fd0}, {0xff80, 0x7f80}, {0xffe0, 0x7fc0}};

/* Host feedback and radio test mode. */
enum { REPEAT_TICK_MS = 10, REPEAT_TICKS = 5, STOP_REPEATS = 2, REPEAT_CONTINUOUS = 0xff };

void service_repeat(void)
{
    if (clock_time_exceed(repeat_tick, REPEAT_TICK_MS * 1000)) {
        repeat_tick = clock_time();
        if (repeat_count && ++repeat_ticks >= REPEAT_TICKS) {
            repeat_ticks = 0;
            switch (repeat_count) {
                case REPEAT_CONTINUOUS:
                    break;
                default:
                    --repeat_count;
                    break;
            }
            if (!queue_size(&radio_command_queue))
                queue_command(&radio_command_queue, repeat_data, repeat_length);
        }
    }
}

void queue_output(u8 enabled)
{
    if (enabled)
        queue_command(&radio_command_queue, output_data, output_length);
}

/* Return one if the caller needs to enqueue the new command. */
static inline u8 replace_queued_output(void)
{
    if (queue_size(&radio_command_queue)) {
        Command *cmd = queue_front(&radio_command_queue);
        switch (cmd->data[2]) {
            case CMD_OUTPUT:
                memcpy(cmd->data, output_data, output_length);
                return 0;
        }
    }
    return 1;
}

u8 rumble(u8 left, u8 right, u8 c, u8 d, u8 e)
{
    output_length = 10;
    output_data[0] = SYNC_FIRST;
    output_data[1] = SYNC_SECOND;
    output_data[2] = CMD_OUTPUT;
    output_data[3] = left;
    output_data[4] = right;
    output_data[5] = c;
    output_data[6] = d;
    output_data[7] = e;
    output_data[8] = 0;
    output_data[9] = 0;

    /* Send AA/AA and BB/BB once, without replacing a queued command. */
    if (output_data[3] != 0xaa) {
        if (output_data[4] != 0xbb || output_data[3] != 0xbb)
            goto repeat;
    } else if (output_data[4] != 0xaa) {
        goto repeat;
    }
    return 1;

repeat:
    if (!output_data[3] && !output_data[4])
        repeat_count = STOP_REPEATS;
    else
        repeat_count = REPEAT_CONTINUOUS;
    repeat_length = 10;
    memcpy(repeat_data, output_data, 10);
    return replace_queued_output();
}

typedef struct {
    u8 sync[2], command, length;
    u8 operation, power, channel;
} ModeRequest;

static int can_set_mode(u8 command)
{
    if (command == TONE_EXIT || command == TONE_SET || command == TONE_STOP)
        return 1;
    return 0;
}

void send_mode(u8 *p, u8 n)
{
    const ModeRequest *request = (const ModeRequest *)p;
    (void)n;
    u8 data[REPORT_SIZE] = {0};
    u8 power = 0, channel = 0;
    u8 ok = 0;
    const int command = request->operation;
    if (command >= TONE_EXIT && command <= TONE_QUERY && request->power < 64) {
        ok = 1;
        if (can_set_mode(command))
            ok = set_test_mode(command, request->power, request->channel);
    }

    read_mode(&power, &channel);
    data[0] = SYNC_FIRST;
    data[1] = SYNC_SECOND;
    data[2] = CMD_MODE;
    data[3] = 6;
    data[4] = ok;
    data[5] = receiver_config.test_enabled == 1;
    data[6] = power;
    data[7] = channel;
    data[8] = byte_sum(data + 2, 6);
    send_controller(data, REPORT_SIZE);
}

void usb_changed(u8 status)
{
    if (last_usb == 0 && status == 1) {
        repeat_length = 10;
        repeat_data[0] = SYNC_FIRST;
        repeat_data[1] = SYNC_SECOND;
        repeat_data[2] = CMD_OUTPUT;
        repeat_data[3] = 0x30;
        repeat_data[4] = 0x30;
        memset(repeat_data + 5, 0, 5);
        repeat_count = 254;
        if (queue_size(&radio_command_queue)) {
            Command *cmd = queue_front(&radio_command_queue);
            if (cmd->data[2] == CMD_OUTPUT) {
                memcpy(cmd->data, repeat_data, repeat_length);
                repeat_data[3] = 0;
                repeat_data[4] = 0;
                return;
            }
        }
    }
    last_usb = status;
}

/* Input cache, motion detection and USB service. */
void init_input_state(void)
{
    LegacyInput *s = &controller_state;
    if (default_input_mode == 1)
        s->mode = 3;
    else if (!default_input_mode)
        s->mode = 0xa5;
    s->lx = 128;
    s->ly = 128;
    s->rx = 128;
    s->ry = 128;
    for (size_t i = 0; i < sizeof s->reset_prefix; i++)
        s->reset_prefix[i] = 0;
    s->lt = 0;
    s->rt = 0;
    for (size_t i = 0; i < sizeof s->reset_bytes; i++)
        s->reset_bytes[i] = 0;
    s->reset_word = 0;
    for (size_t i = 0; i < sizeof s->reset_tail; i++)
        s->reset_tail[i] = 0;
}

static inline void put_axes(s16 *a)
{
    input_buffer.raw[6] = a[1];
    input_buffer.raw[7] = a[1] >> 8;
    input_buffer.raw[8] = a[0];
    input_buffer.raw[9] = a[0] >> 8;
    input_buffer.raw[10] = a[3];
    input_buffer.raw[11] = a[3] >> 8;
    input_buffer.raw[12] = a[2];
    input_buffer.raw[13] = a[2] >> 8;
}

void service_motion(void)
{
    s16 axes[4] = {0};
    u8 phase = mode_delay;
    if (!phase)
        return;
    if (phase == 1) {
        if (clock_time_exceed(motion_time, 1000)) {
            first_motion = motion_time;
            set_axes(current_axes.values, axes, axis_mode, 1);
            put_axes(axes);
            send_xinput(input_buffer.raw, XINPUT_SIZE);
            mode_delay = 2;
            repeat_time_ms = clock_time();
            step = 0;
        }
    } else if (clock_time_exceed(repeat_time_ms, 1000)) {
        set_axes(current_axes.values, axes, axis_mode, step);
        put_axes(axes);
        if (phase == 2) {
            send_xinput(input_buffer.raw, XINPUT_SIZE);
            repeat_time_ms = clock_time();
            if (++step >= 200) {
                step = 0;
                if (mode_delay)
                    mode_delay = 0;
            }
        }
    }
}

void reset_motion(void)
{
    memset(&previous_axes, 0, sizeof previous_axes);
    memset(&current_axes, 0, sizeof current_axes);
    mode_delay = 0;
    motion_time = 0;
}

/* Same filter as the pad's host.c. Here it runs on a packed USB report. */
static inline void filter_sticks(u16 *axis, int mode)
{
    if (!axis)
        return;
    int idx = mode;
    if ((u8)(mode - 1) > 4)
        idx = 2;
    u16 mask = axis_table[idx].mask;
    u16 limit = axis_table[idx].limit;
    for (int i = 0; i < 4; i++) {
        s16 raw = axis[i];
        u16 value = abs(raw) & mask;
        axis[i] = raw > 0 ? value : -value;
        if ((s16)axis[i] >= limit)
            axis[i] = 32767;
        else if ((s16)axis[i] <= -limit)
            axis[i] = -32768;
    }
}

void service_input(void)
{
    if (usb_enabled != 1)
        return;
    if (version_pending) {
        memset(version_report, 0, sizeof version_report);
        version_report[0] = SYNC_FIRST;
        version_report[1] = SYNC_SECOND;
        version_report[2] = CMD_VERSION;
        version_report[3] = 1;
        version_report[5] = 2;
        version_report[7] = RECEIVER_VERSION_LO;
        version_report[8] = RECEIVER_VERSION_HI;
        version_report[9] = byte_sum(version_report + 2, 7);
        send_controller(version_report, 32);
        version_pending = 0;
    }
    if (queue_size(&uart_reply_queue)) {
        Command *cmd = queue_front(&uart_reply_queue);
        if (cmd->length > 32)
            cmd->length = 32;
        u8 report[35] = {0};
        memcpy(report, cmd->data, cmd->length);
        if (send_controller(report, cmd->length) == 1)
            queue_pop(&uart_reply_queue);
    } else if (ef_pending) {
        /* A busy endpoint still consumes the pending report in this release. */
        send_controller(ef_data, REPORT_SIZE);
        ef_pending = 0;
    }
    if (input_ready) {
        XReport *pad = (XReport *)input_buffer.xinput;
        filter_sticks(pad->axes, axis_mode);
        int ok = send_xinput(input_buffer.xinput, XINPUT_SIZE);
        if (ok == 1) {
            if (receiver_config.report_stats == 2)
                change_mode(2);
        } else if (receiver_config.report_stats == 2)
            change_mode(3);
        input_ready = 0;
        u8 *axis = input_buffer.xinput + 6;
        current_axes.lx = (axis[1] << 8) | axis[0];
        current_axes.ly = (axis[3] << 8) | axis[2];
        current_axes.rx = (axis[5] << 8) | axis[4];
        current_axes.ry = (axis[7] << 8) | axis[6];
        mode_delay = 0;
        for (int i = 0; i < 4; i++) {
            if (previous_axes.values[i] != current_axes.values[i] &&
                abs(previous_axes.values[i] - current_axes.values[i]) > 100) {
                previous_axes = current_axes;
                mode_delay = 1;
                motion_time = clock_time();
                break;
            }
        }
    }
    if (clock_time_exceed(desktop_tick, 1000)) {
        desktop_tick = clock_time();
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
    if (!host_length)
        return;
    u8 result = 0;
    if (!host_data[0] && host_data[1] == 8) {
        if (!reconnect_step) {
            if (host_data[3] == 0xab && host_data[4] == 0xba) {
                reconnect_step = 1;
                return;
            }
        } else if (reconnect_step == 1) {
            if (host_data[3] == 0xba && host_data[4] == 0xab) {
                reconnect_step = 2;
                return;
            }
            reconnect_step = 0;
        } else if (reconnect_step == 2) {
            if (host_data[3] == 0xab && host_data[4] == 0xba) {
                reconnect_step = 3;
                return;
            }
            reconnect_step = 0;
        } else if (reconnect_step == 3) {
            reconnect_step = 0;
            reconnect();
            return;
        }
        result = rumble(host_data[3], host_data[4], 0, 0, 0);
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

static inline void save_pending(u8 n)
{
    expire_pending();
    int slot = free_slot();
    /* Replace the oldest request if all four slots are in use. */
    if (slot < 0) {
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
        if (best == NO_SLOT)
            return;
        slot = best;
        if ((u8)slot < PENDING_SLOTS && pending[slot].status.active)
            pending[slot].status.active = 0;
    }
    Pending *item = &pending[slot];
    u32 now = clock_time();
    ++item->status.token;
    item->status.active = 1;
    item->status.attempts = 0;
    item->status.start = now;
    item->status.deadline = now + RETRY_TIMEOUT_US * CLOCK_16M_SYS_TIMER_CLK_1US;
    item->length = n;
    memcpy(item->bytes, output_data, n);
}

void handle_output(const u8 *src, u32 len)
{
    u8 n = len;
    host_length = n;
    memcpy(host_data, src, n);
    if (host_data[0] == SYNC_FIRST && host_data[1] == SYNC_SECOND) {
        u8 cmd = host_data[2];
        if (cmd == CMD_CHANNEL_REPORT) {
            if (host_data[4] == 1) {
                memset(channel_report, 0, sizeof channel_report);
                channel_samples = 0;
                channel_tick = clock_time();
                receiver_config.channel_stats = 1;
            } else if (host_data[4] == 2) {
                memset(channel_report, 0, sizeof channel_report);
                channel_samples = 0;
                channel_tick = 0;
                receiver_config.channel_stats = 0;
            }
        } else if (cmd == CMD_MODE)
            send_mode(host_data, n);
        else if (cmd == CMD_VERSION)
            version_pending = 1;
        else {
            if (cmd == CMD_PACKET_COUNTS) {
                if (host_data[4] == 2)
                    receiver_config.packet_counts = 0;
            }
            memcpy(output_data, host_data, n);
            output_length = n + 2;
            if (cmd == CMD_SPECIAL) {
                if (output_length <= 39) {
                    memcpy(special, output_data, output_length);
                    special_length = output_length;
                    special_pending = 1;
                }
            } else if (cmd == CMD_OUTPUT_TIMED) {
                if (output_length <= 39)
                    save_pending(output_length);
            } else
                queue_output(1);
        }
    } else if (!host_data[0] && host_data[1] == 8)
        handle_rumble();
}
