/* UART input dispatch and the direct USB path, stock behavior only. */
#include "platform.h"
#include "b80_registers.h"
#include "protocol.h"
#include "rf_layout.h"
#include "desktop.h"

typedef struct __attribute__((aligned(4))) {
    u8 id, len, buttons_lo, buttons_hi, lt, rt;
    u16 axes[4];
    u8 tail[6];
} XReport;

typedef char report_size[sizeof(XReport) == XINPUT_SIZE ? 1 : -1];
extern XReport last_xinput;
extern u8 last_uart[REPORT_SIZE], config[], report_buffer[36], mode_word[4];
extern u8 byte_sum(const u8 *, unsigned);
extern void stage_ef(const u8 *), stage_ee(const u8 *), stage20(const u8 *), forward_ef(void);
extern int usb_ep1(const u8 *, u8);
extern void filter_axes(u16 *, int);
extern void *memcpy(void *, const void *, unsigned);
extern int memcmp(const void *, const void *, unsigned);
extern void set_analog_flag(int on);

/* UART frames include the two sync bytes and a trailing additive checksum.
 * Preserve the two separate paths, including EP1 cache updates on busy. */
FN(parse_input)
int parse_input(void)
{
    u8 *raw = uart_in.payload;
    if (raw[0] != SYNC_FIRST || raw[1] != SYNC_SECOND || uart_in.n != REPORT_SIZE)
        return 0;
    if (__builtin_expect(byte_sum(raw + 2, REPORT_SUM_BYTES) != raw[REPORT_SIZE - 1], 0))
        return 0;

    memcpy(last_uart, raw, REPORT_SIZE);
    /* Preserve the base separately from the one-byte payload offset.
     * Empty constraints here and below affect allocation only. */
    u8 *buffer = report_buffer;
    __asm__("" : "+r"(buffer));
    u8 *msg = buffer + 1;
    memcpy(msg, raw, REPORT_SIZE);
    __asm__("" : "+r"(buffer));
    if (buffer[3] == CMD_EF) {
        stage_ef(msg);
        if (desktop_active == PATH_DIRECT_USB)
            forward_ef();
    } else if (buffer[3] == CMD_INPUT) {
        if (buffer[4] == INPUT_XINPUT) {
            if (desktop_active == PATH_DIRECT_USB) {
                u8 *short_packet = buffer + 5;
                __asm__("" : "+r"(short_packet));
                filter_axes((u16 *)(buffer + 11), mode_word[0]);
                usb_ep1(short_packet, XINPUT_SIZE);
            } else
                stage20(buffer + 5);
        } else if (buffer[4] == INPUT_FORGET_PEER) {
            if (config[CFG_MODE] == MODE_RADIO)
                config[CFG_FORGET_PEER] = 1;
        } else if (buffer[4] == INPUT_FULL) {
            FullInput *p = (FullInput *)(buffer + 4);
            u8 groups = p->groups;
            if (desktop_active == PATH_DIRECT_USB) {
                if (groups & GROUP_GAMEPAD) {
                    XReport report = {0};
                    report.len = XINPUT_SIZE;
                    u16 buttons = p->buttons;
                    __asm__("" : "+r"(buttons));
                    report.buttons_lo = buttons;
                    report.buttons_hi = buttons >> 8;
                    report.lt = p->lt;
                    report.rt = p->rt;
                    report.axes[0] = p->lx;
                    report.axes[1] = p->ly;
                    report.axes[2] = p->rx;
                    report.axes[3] = p->ry;
                    filter_axes(report.axes, mode_word[0]);
                    if (memcmp(&last_xinput, &report, XINPUT_SIZE)) {
                        /* 0x1226..0x1234: stock updates the cache even when EP1 is busy. */
                        usb_ep1((u8 *)&report, XINPUT_SIZE);
                        last_xinput = report;
                    }
                }
                u8 high = buffer[31];
                if (groups & GROUP_DESKTOP) {
                    last_desktop_tick = SYSTEM_TICK;
                    merge_desktop(groups & GROUP_DESKTOP, p, high, &held);
                    stage_desktop(&held, &last_sent, &desktop_data, &desktop_pending);
                    u8 scroll = p->extra >> 8;
                    if ((groups & MOUSE) && (p->dx || __builtin_expect(!!scroll, 0) || p->dy)) {
                        /* Load both motion fields before updating desktop_data. */
                        enum { DY = __builtin_offsetof(FullInput, dy) };
                        unsigned lo = ((u8 *)p)[DY];
                        unsigned hi = ((u8 *)p)[DY + 1];
                        __asm__("" : : "r"(lo), "r"(hi));
                        desktop_data.dx = p->dx;
                        __asm__("" : "+r"(lo), "+r"(hi));
                        desktop_data.dy = lo | (hi << 8);
                        wheel = scroll;
                        desktop_data.mouse = held.mouse;
                        desktop_pending |= MOUSE;
                    }
                } else if (!desktop_empty(&held)) {
                    clear_desktop(&held);
                    stage_desktop(&held, &last_sent, &desktop_data, &desktop_pending);
                }
            } else
                stage_ee(buffer + 1);
        } else if (buffer[4] == INPUT_ANALOG_FLAG) {
            if (buffer[5] == 0)
                set_analog_flag(0);
            else
                set_analog_flag(1);
        } else if (buffer[4] == INPUT_AXIS_MODE) {
            if (desktop_active == PATH_DIRECT_USB)
                mode_word[0] = buffer[5];
            else if (config[CFG_MODE] == MODE_RADIO) {
                /* Keep this dispatch distinct from the fallback below. */

                __asm__("" : : "r"(buffer));
                queue_command(&command_queue, buffer + 1, REPORT_SIZE);
            }
        }
    } else if (desktop_active == PATH_DIRECT_USB) {
        u8 copy[REPORT_SIZE];
        memcpy(copy, msg, REPORT_SIZE);
        send_other(copy, REPORT_SIZE);
    } else if (config[CFG_MODE] == MODE_RADIO)
        queue_command(&command_queue, msg, REPORT_SIZE);
    __asm__("" : "+r"(buffer));
    memset(buffer + 1, 0, REPORT_SIZE);
    return 1;
}
