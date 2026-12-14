/* Parse controller input and forward host commands. */
#include <stdbool.h>
#include <string.h>
#include "compiler.h"
#include "app.h"
#include "b80_registers.h"

InputState input_state;
u8 reserved_after_input[24];
u8 host_packet[45];

u8 default_input_mode = 1;

/* Both rings keep the twelve slots used by the F5. */
Queue uart_reply_queue = {39, 12, 0, 0, reply_storage};
Queue radio_command_queue = {39, 12, 0, 0, command_storage};

static int valid_report_length(u32 n)
{
    if (n != REPORT_SIZE)
        return 0;
    return 1;
}

static inline u8 *frame_data(void *buffer)
{
    return (u8 *)buffer + offsetof(InputFrame, data);
}

static int can_set_mode(u8 mode)
{
    if (mode <= MODE_EMI)
        return 1;
    return 0;
}

_attribute_ram_code_sec_ int parse_input(void)
{
    const u8 *raw = uart_in.payload;
    const bool synced = raw[0] == SYNC_FIRST && raw[1] == SYNC_SECOND;
    if (!synced || !valid_report_length(uart_in.n) ||
        byte_sum(raw + 2, REPORT_SUM_BYTES) != raw[REPORT_SIZE - 1])
        return 0;

    memcpy(last_uart, raw, REPORT_SIZE);
    InputFrame *frame = (void *)report_buffer.bytes;
    u8 *msg = frame->data;
    memcpy(msg, raw, REPORT_SIZE);
    if (msg[2] == CMD_EF) {
        stage_ef(msg);
        if (desktop_active == PATH_DIRECT_USB)
            forward_ef();
    } else if (msg[2] == CMD_INPUT) {
        if (msg[3] == INPUT_XINPUT) {
            if (desktop_active == PATH_DIRECT_USB) {
                WireXReport *short_packet = (WireXReport *)(msg + 4);
                /* In the short wire report axes start at msg+10. The original
                 * code passes this odd address straight to the halfword filter. */
                filter_axes(short_packet->axes, axis_mode);
                usb_ep1((u8 *)short_packet, XINPUT_SIZE);
            } else
                stage20(msg + 4);
        } else if (msg[3] == INPUT_FORGET_PEER) {
            if (app_config[CFG_MODE] == MODE_RADIO)
                app_config[CFG_FORGET_PEER] = 1;
        } else if (msg[3] == INPUT_FULL) {
            const FullInput *p = (const FullInput *)(msg + 3);
            u8 groups = p->groups;
            if (desktop_active == PATH_DIRECT_USB) {
                if (groups & GROUP_GAMEPAD) {
                    XReport report = {.len = XINPUT_SIZE};
                    u16 buttons = p->buttons;
                    report.buttons_lo = buttons;
                    report.buttons_hi = buttons >> 8;
                    report.lt = p->lt;
                    report.rt = p->rt;
                    report.axes[0] = p->lx;
                    report.axes[1] = p->ly;
                    report.axes[2] = p->rx;
                    report.axes[3] = p->ry;
                    filter_axes(report.axes, axis_mode);
                    if (memcmp(&last_xinput, &report, XINPUT_SIZE)) {
                        /* 0x1226..0x1234: stock updates the cache even when EP1 is busy. */
                        usb_ep1((u8 *)&report, XINPUT_SIZE);
                        last_xinput = report;
                    }
                }
                /* Last byte before the checksum, including the frame prefix. */
                u8 high = report_buffer.bytes[REPORT_SIZE - 1];
                if (groups & GROUP_DESKTOP) {
                    last_desktop_tick = SYSTEM_TICK;
                    merge_desktop(groups & GROUP_DESKTOP, p, high, &held);
                    FullInput *out = &desktop_data;
                    stage_desktop(&held, &last_sent, out, &desktop_pending);

                    u8 scroll = p->extra >> 8;
                    const bool scrolling = scroll != 0;
                    if ((groups & MOUSE) && (p->dx || scrolling || p->dy)) {
                        out->dx = p->dx;
                        out->dy = p->dy;
                        wheel = scroll;
                        out->mouse = held.mouse;
                        desktop_pending |= MOUSE;
                    }
                } else if (!desktop_empty(&held)) {
                    clear_desktop(&held);
                    stage_desktop(&held, &last_sent, &desktop_data, &desktop_pending);
                }
            } else
                stage_ee(frame_data(report_buffer.bytes));
        } else if (msg[3] == INPUT_ANALOG_FLAG) {
            if (report_buffer.bytes[5] == 0)
                set_analog_flag(0);
            else
                set_analog_flag(1);
        } else if (msg[3] == INPUT_AXIS_MODE) {
            if (desktop_active == PATH_DIRECT_USB)
                axis_mode = report_buffer.bytes[5];
            else if (app_config[CFG_MODE] == MODE_RADIO) {
                queue_command(&radio_command_queue, frame_data(report_buffer.bytes), REPORT_SIZE);
            }
        }
    } else if (desktop_active == PATH_DIRECT_USB) {
        u8 copy[REPORT_SIZE];
        memcpy(copy, msg, REPORT_SIZE);
        send_other(copy, REPORT_SIZE);
    } else if (app_config[CFG_MODE] == MODE_RADIO)
        queue_command(&radio_command_queue, msg, REPORT_SIZE);

    memset(frame_data(report_buffer.bytes), 0, REPORT_SIZE);
    return 1;
}

_attribute_ram_code_sec_ void send_reply(void)
{
    if (queue_size(&uart_reply_queue)) {
        u8 msg[REPORT_SIZE] = {0};
        u8 *first = queue_front(&uart_reply_queue);
        if (first[0] > REPORT_SIZE)
            first[0] = REPORT_SIZE;
        memcpy(msg, first + 2, first[0]);
        msg[REPORT_SIZE - 1] = byte_sum(msg + 2, REPORT_SUM_BYTES);
        uart_reply(REPORT_SIZE, msg);
        queue_pop(&uart_reply_queue);
    } else if (reply_pending == 1) {
        reply_pending = 0;
        uart_reply(REPORT_SIZE, reply_packet);
    }
}

int report_changed(const u8 *report, u8 n)
{
    int changed = 0;
    if (n != report_flag) {
        report_flag = n;
        for (u8 i = 0; i < n; i++)
            previous_report[i] = report[i];
        changed = 1;
    } else {
        report_flag = n;
        for (u8 i = 0; i < n; i++) {
            if (report[i] != previous_report[i]) {
                previous_report[i] = report[i];
                changed = 1;
            }
        }
    }
    return changed;
}

void report_mode(const u8 *p, u8 n)
{
    u8 data[REPORT_SIZE] = {0};
    u8 a = 0, b = 0;
    u8 ok = 0;
    int mode = p[4];
    if ((unsigned)mode < 4 && p[5] < 64) {
        ok = 1;
        if (can_set_mode(mode))
            ok = set_test_mode(mode, p[5], p[6]);
    }

    read_mode(&a, &b);
    data[0] = SYNC_FIRST;
    data[1] = SYNC_SECOND;
    data[2] = CMD_MODE;
    data[3] = 6;
    data[4] = ok;
    data[5] = app_config[CFG_MODE] == MODE_EMI;
    data[6] = a;
    data[7] = b;
    data[8] = byte_sum(data + 2, 6);
    send_other(data, REPORT_SIZE);
}

void report_version(const u8 *p, u8 n)
{
    u8 data[REPORT_SIZE] = {0};
    data[0] = SYNC_FIRST;
    data[1] = SYNC_SECOND;
    data[2] = CMD_VERSION;
    data[3] = 1;
    data[5] = 1;
    data[7] = RF_VERSION_LO;
    data[8] = RF_VERSION_HI;
    data[9] = byte_sum(data + 2, 7);
    send_other(data, REPORT_SIZE);
}

void handle_output(const u8 *src, u32 len)
{
    u8 n = len;
    if (n > REPORT_SIZE)
        return;
    host_size = n;
    u8 *p = host_packet;
    memcpy(p, src, n);
    if (!p[0] && p[1] == 8) {
        p[0] = SYNC_FIRST;
        p[1] = SYNC_SECOND;
        p[2] = CMD_OUTPUT;
        p[REPORT_SIZE - 1] = byte_sum(p + 2, REPORT_SUM_BYTES);
        remember_output(p, REPORT_SIZE);
        uart_reply(REPORT_SIZE, p);
    } else if (p[0] == SYNC_FIRST && p[1] == SYNC_SECOND) {
        if (p[2] == CMD_MODE) {
            report_mode(p, n);
        } else if (p[2] == CMD_VERSION) {
            report_version(p, n);
        } else {
            p[REPORT_SIZE - 1] = byte_sum(p + 2, REPORT_SUM_BYTES);
            uart_reply(REPORT_SIZE, p);
        }
    } else if (p[0] == 0xaa && p[1] == 0xab && p[2] == 17) {
        send_other(p, REPORT_SIZE);
    }
    memset(p, 0, sizeof host_packet);
}
