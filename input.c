/* Parse UART input and dispatch controller reports. */
#include "timer.h"
#include "app.h"
#include <stdbool.h>
#include <string.h>

static XReport last_xinput_report;
u8 short_report[7] = {0};
Report last_ef_report = {{0}};
u8 last_report_length = 0;
u8 host_payload_length = 0;

u8 default_input_mode = 1;

/* Stock uses 12 slots and index & 11, so slots 4 through 7 are skipped. */
Queue uart_reply_queue = QUEUE_INIT(reply_storage);
Queue radio_command_queue = QUEUE_INIT(command_storage);

static int valid_report_length(u32 n)
{
    if (n != REPORT_SIZE)
        return 0;
    return 1;
}

static inline u8 *frame_data(void *buffer)
{
    return (u8 *)buffer + offsetof(InputFrame, report);
}

_attribute_ram_code_sec_ int parse_input(void)
{
    const u8 *raw = uart_rx_frame.payload;
    const bool synced = raw[0] == SYNC_FIRST && raw[1] == SYNC_SECOND;
    if (!synced || !valid_report_length(uart_rx_frame.n) ||
        byte_sum(raw + 2, REPORT_SUM_BYTES) != raw[REPORT_SIZE - 1])
        return 0;

    memcpy(last_uart_input, raw, REPORT_SIZE);
    InputFrame *frame = (void *)report_buffer.bytes;
    u8 *msg = frame->report.bytes;
    memcpy(msg, raw, REPORT_SIZE);
    if (frame->report.command == CMD_EF) {
        stage_ef(&frame->report);
        if (desktop_active == PATH_DIRECT_USB)
            forward_ef();
    } else if (frame->report.command == CMD_INPUT) {
        if (frame->report.type == INPUT_XINPUT) {
            if (desktop_active == PATH_DIRECT_USB) {
                XReport *short_packet = (XReport *)(msg + offsetof(Report, xinput));
                /* In the short wire report axes start at msg+10. The original
                 * code passes this odd address straight to the halfword filter. */
                filter_axes(short_packet->axes, axis_mode);
                usb_ep1((u8 *)short_packet, XINPUT_SIZE);
            } else
                stage_xinput(msg + offsetof(Report, xinput));
        } else if (frame->report.type == INPUT_FORGET_PEER) {
            if (app_config.mode == MODE_RADIO)
                app_config.forget_peer = 1;
        } else if (frame->report.type == INPUT_FULL) {
            const FullInput *p = (const FullInput *)(msg + offsetof(Report, input));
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
                    if (memcmp(&last_xinput_report, &report, XINPUT_SIZE)) {
                        /* 0x1226..0x1234: stock updates the cache even when EP1 is busy. */
                        usb_ep1((u8 *)&report, XINPUT_SIZE);
                        last_xinput_report = report;
                    }
                }
                /* The high system byte immediately precedes the checksum. */
                u8 high = report_buffer.frame.report.bytes[REPORT_SIZE - 2];
                if (groups & GROUP_DESKTOP) {
                    last_desktop_tick = clock_time();
                    merge_desktop(groups & GROUP_DESKTOP, p, high, &desktop_held);
                    FullInput *out = &desktop_input;
                    stage_desktop(&desktop_held, &desktop_reported, out, &desktop_dirty_mask);

                    u8 scroll = p->extra >> 8;
                    const bool scrolling = scroll;
                    if ((groups & MOUSE) && (p->dx || scrolling || p->dy)) {
                        out->dx = p->dx;
                        out->dy = p->dy;
                        wheel = scroll;
                        out->mouse = desktop_held.mouse;
                        desktop_dirty_mask |= MOUSE;
                    }
                } else if (!desktop_empty(&desktop_held)) {
                    clear_desktop(&desktop_held);
                    stage_desktop(&desktop_held, &desktop_reported, &desktop_input,
                                  &desktop_dirty_mask);
                }
            } else
                stage_ee((const Report *)frame_data(report_buffer.bytes));
        } else if (frame->report.type == INPUT_ANALOG_FLAG) {
            if (report_buffer.frame.report.value == 0)
                set_analog_flag(0);
            else
                set_analog_flag(1);
        } else if (frame->report.type == INPUT_AXIS_MODE) {
            if (desktop_active == PATH_DIRECT_USB)
                axis_mode = report_buffer.frame.report.value;
            else if (app_config.mode == MODE_RADIO) {
                queue_command(&radio_command_queue, frame_data(report_buffer.bytes), REPORT_SIZE);
            }
        }
    } else if (desktop_active == PATH_DIRECT_USB) {
        u8 copy[REPORT_SIZE];
        memcpy(copy, msg, REPORT_SIZE);
        send_other(copy, REPORT_SIZE);
    } else if (app_config.mode == MODE_RADIO)
        queue_command(&radio_command_queue, msg, REPORT_SIZE);

    memset(frame_data(report_buffer.bytes), 0, REPORT_SIZE);
    return 1;
}

_attribute_ram_code_sec_ void send_reply(void)
{
    if (queue_size(&uart_reply_queue)) {
        u8 msg[REPORT_SIZE] = {0};
        Command *first = queue_front(&uart_reply_queue);
        if (first->length > REPORT_SIZE)
            first->length = REPORT_SIZE;
        memcpy(msg, first->data, first->length);
        msg[REPORT_SIZE - 1] = byte_sum(msg + 2, REPORT_SUM_BYTES);
        uart_reply(REPORT_SIZE, msg);
        queue_pop(&uart_reply_queue);
    } else if (uart_reply_pending == 1) {
        uart_reply_pending = 0;
        uart_reply(REPORT_SIZE, uart_reply_buffer);
    }
}

int report_changed(const u8 *report, u8 n)
{
    int changed = 0;
    if (n != last_report_length) {
        last_report_length = n;
        for (u8 i = 0; i < n; i++)
            previous_report[i] = report[i];
        changed = 1;
    } else {
        last_report_length = n;
        for (u8 i = 0; i < n; i++) {
            if (report[i] != previous_report[i]) {
                previous_report[i] = report[i];
                changed = 1;
            }
        }
    }
    return changed;
}
