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
extern u8 reply_pending, reply_packet[REPORT_SIZE], previous_path;
extern u8 byte_sum(const u8 *, unsigned), uart_reply(u8, const void *);
extern void stage_ef(const u8 *), stage_ee(const u8 *), stage20(const u8 *), forward_ef(void);
extern int usb_ep1(const u8 *, u8);
extern void filter_axes(u16 *, int);
extern void *memcpy(void *, const void *, unsigned);
extern int memcmp(const void *, const void *, unsigned);
extern u8 analog_read(u8);
extern void analog_write(u8, u8);
extern void start_reboot(void);

FN(set_analog_flag)
void set_analog_flag(int on)
{
    u8 v = analog_read(11);
    if (on)
        v |= 0x80;
    else
        v &= 0x7f;
    analog_write(11, v);
}

FN(request_reboot)
void request_reboot(void)
{
    start_reboot();
}

FN(select_direct)
void select_direct(void)
{
    desktop_active = PATH_DIRECT_USB;
    if (config[CFG_MODE] != MODE_EMI)
        config[CFG_MODE] = MODE_USB;
}

FN(update_path)
void update_path(void)
{
    if (config[CFG_MODE] == MODE_EMI)
        return;
    if (!(GPIO_B_IN & 64)) {
        if ((USB_HOST_CONNECTED & 128) && (IRQ_SOURCE & 8) && (USB_MDEV & 4)) {
            if (desktop_active != PATH_USB_IRQ) {
                desktop_active = PATH_USB_IRQ;
                config[CFG_MODE] = MODE_RADIO;
            }
        }
    } else if (desktop_active != PATH_GPIO) {
        desktop_active = PATH_GPIO;
        config[CFG_MODE] = MODE_RADIO;
    }
    if (previous_path != desktop_active) {
        if (previous_path == PATH_DIRECT_USB)
            request_reboot();
        previous_path = desktop_active;
    }
}

FN(send_reply)
void send_reply(void)
{
    if (queue_size(&reply_queue)) {
        u8 msg[REPORT_SIZE] = {0};
        u8 *first = queue_front(&reply_queue);
        if (first[0] > REPORT_SIZE)
            first[0] = REPORT_SIZE;
        memcpy(msg, first + 2, first[0]);
        msg[REPORT_SIZE - 1] = byte_sum(msg + 2, REPORT_SUM_BYTES);
        uart_reply(REPORT_SIZE, msg);
        queue_pop(&reply_queue);
    } else if (reply_pending == 1) {
        reply_pending = 0;
        uart_reply(REPORT_SIZE, reply_packet);
    }
}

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
    u8 *msg = report_buffer + 1;
    /* Retain the buffer base separately from the one-byte payload offset. */
    __asm__("" : : "r"(report_buffer));
    memcpy(msg, raw, REPORT_SIZE);
    if (msg[2] == CMD_EF) {
        stage_ef(msg);
        if (desktop_active == PATH_DIRECT_USB)
            forward_ef();
    } else if (msg[2] == CMD_INPUT) {
        if (msg[3] == INPUT_XINPUT) {
            if (desktop_active == PATH_DIRECT_USB) {
                filter_axes((u16 *)(msg + 10), mode_word[0]);
                usb_ep1(msg + 4, XINPUT_SIZE);
            } else
                stage20(msg + 4);
        } else if (msg[3] == INPUT_FORGET_PEER) {
            if (config[CFG_MODE] == MODE_RADIO)
                config[CFG_FORGET_PEER] = 1;
        } else if (msg[3] == INPUT_FULL) {
            FullInput *p = (FullInput *)(msg + 3);
            u8 groups = p->groups;
            if (desktop_active == PATH_DIRECT_USB) {
                if (groups & GROUP_GAMEPAD) {
                    XReport report = {0};
                    report.len = XINPUT_SIZE;
                    report.buttons_lo = p->buttons;
                    report.buttons_hi = p->buttons >> 8;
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
                u8 high = msg[30];
                if (groups & GROUP_DESKTOP) {
                    last_desktop_tick = SYSTEM_TICK;
                    merge_desktop(groups & GROUP_DESKTOP, p, high, &held);
                    stage_desktop(&held, &last_sent, &desktop_data, &desktop_pending);
                    u8 scroll = p->extra >> 8;
                    if ((groups & MOUSE) && (p->dx || scroll || p->dy)) {
                        /* Load both motion fields before updating desktop_data. */
                        __asm__("" : : "r"(p->dy));
                        desktop_data.dx = p->dx;
                        desktop_data.dy = p->dy;
                        wheel = scroll;
                        desktop_data.mouse = held.mouse;
                        desktop_pending |= MOUSE;
                    }
                } else if (!desktop_empty(&held)) {
                    clear_desktop(&held);
                    stage_desktop(&held, &last_sent, &desktop_data, &desktop_pending);
                }
            } else
                stage_ee(msg);
        } else if (msg[3] == INPUT_ANALOG_FLAG) {
            if (msg[4] == 0)
                set_analog_flag(0);
            else
                set_analog_flag(1);
        } else if (msg[3] == INPUT_AXIS_MODE) {
            if (desktop_active == PATH_DIRECT_USB)
                mode_word[0] = msg[4];
            else if (config[CFG_MODE] == MODE_RADIO) {
                /* Keep this dispatch distinct from the fallback below. */
                __asm__("" : : "r"(report_buffer));
                queue_command(&command_queue, msg, REPORT_SIZE);
            }
        }
    } else if (desktop_active == PATH_DIRECT_USB) {
        u8 copy[REPORT_SIZE];
        memcpy(copy, msg, REPORT_SIZE);
        send_other(copy, REPORT_SIZE);
    } else if (config[CFG_MODE] == MODE_RADIO)
        queue_command(&command_queue, msg, REPORT_SIZE);
    memset(msg, 0, REPORT_SIZE);
    return 1;
}
