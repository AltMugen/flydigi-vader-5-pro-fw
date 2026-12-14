/* UART input dispatch and the direct USB path, stock behavior only. */
#include <stdbool.h>
#include "platform.h"
#include "b80_registers.h"
#include "protocol.h"
#include "rf_layout.h"
#include "desktop.h"

typedef struct __attribute__((may_alias)) {
    u8 id, len, buttons_lo, buttons_hi, lt, rt;
    u16 axes[4];
    u8 tail[6];
} WireXReport;
typedef WireXReport XReport __attribute__((aligned(4)));

typedef char check_axis_offset[__builtin_offsetof(WireXReport, axes) == 6 ? 1 : -1];
typedef char report_size[sizeof(XReport) == XINPUT_SIZE ? 1 : -1];
extern XReport last_xinput;
extern u8 last_uart[REPORT_SIZE], config[], axis_mode;
extern u8 byte_sum(const u8 *, unsigned);
extern void stage_ef(const u8 *), stage_ee(const u8 *), stage20(const u8 *), forward_ef(void);
extern int usb_ep1(const u8 *, u8);
extern void filter_axes(u16 *, int);
extern void *memcpy(void *, const void *, unsigned);
extern int memcmp(const void *, const void *, unsigned);
extern void set_analog_flag(int on);

static inline u8 *frame_data(void *buffer)
{
    return (u8 *)buffer + __builtin_offsetof(InputFrame, data);
}

static int valid_report_length(u32 n)
{
    if (n != REPORT_SIZE)
        return 0;
    return 1;
}

/* UART frames include the two sync bytes and a trailing additive checksum.
 * Preserve the two separate paths, including EP1 cache updates on busy. */
int parse_input(void)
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
            if (config[CFG_MODE] == MODE_RADIO)
                config[CFG_FORGET_PEER] = 1;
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
            else if (config[CFG_MODE] == MODE_RADIO) {
                queue_command(&command_queue, frame_data(report_buffer.bytes), REPORT_SIZE);
            }
        }
    } else if (desktop_active == PATH_DIRECT_USB) {
        u8 copy[REPORT_SIZE];
        memcpy(copy, msg, REPORT_SIZE);
        send_other(copy, REPORT_SIZE);
    } else if (config[CFG_MODE] == MODE_RADIO)
        queue_command(&command_queue, msg, REPORT_SIZE);

    memset(frame_data(report_buffer.bytes), 0, REPORT_SIZE);
    return 1;
}
