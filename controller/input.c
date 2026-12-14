/* Parse UART input and dispatch controller reports. */
#include "timer.h"
#include "uart.h"
#include "app.h"
#include "report_cache.h"
#include <stdbool.h>
#include <string.h>

/* receive_payload strips the two trailer bytes before comparing reports. */
u8 last_radio_report[REPORT_SIZE];
/* The bytes up to xinput_packet have no known owner in this build. */
u8 reserved_after_report_cache[36];

static XReport last_xinput_report;
u8 short_report[7] = {0};
Report last_ef_report = {{0}};
u8 last_report_length = 0;
u8 host_payload_length = 0;

u8 default_input_mode = 1;

Queue uart_reply_queue = QUEUE_INIT(reply_storage);
Queue radio_command_queue = QUEUE_INIT(command_storage);

static int valid_report_length(u32 n)
{
    if (n != REPORT_SIZE)
        return 0;
    return 1;
}

/* A short EE payload starts with the type byte followed by an XInput report. */
static XReport *short_input(Report *packet)
{
    return (XReport *)(packet->payload + 1);
}

static Report *frame_report(void)
{
    return (Report *)(report_buffer.bytes + offsetof(InputFrame, report));
}

static void send_gamepad(const FullInput *p)
{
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
        /* Keep the new report even when EP1 is busy. */
        send_xinput((u8 *)&report, XINPUT_SIZE);
        last_xinput_report = report;
    }
}

static void update_desktop(const FullInput *p, u8 groups)
{
    /* The high system byte immediately precedes the checksum. */
    u8 high = report_buffer.frame.report.input.system.high;
    if (groups & GROUP_DESKTOP) {
        last_desktop_tick = clock_time();
        merge_desktop(groups & GROUP_DESKTOP, p, high, &desktop_held);
        FullInput *out = &desktop_input;
        stage_desktop(&desktop_held, &desktop_reported, out, &desktop_dirty_mask);

        u8 scroll = p->extra >> 8;
        const bool scrolling = scroll != 0;
        if ((groups & MOUSE) && (p->dx || scrolling || p->dy)) {
            out->dx = p->dx;
            out->dy = p->dy;
            wheel = scroll;
            out->mouse = desktop_held.mouse;
            desktop_dirty_mask |= MOUSE;
        }
    } else if (!desktop_empty(&desktop_held)) {
        clear_desktop(&desktop_held);
        stage_desktop(&desktop_held, &desktop_reported, &desktop_input, &desktop_dirty_mask);
    }
}

static inline void dispatch_report(const u8 *raw)
{
    InputFrame *frame = (InputFrame *)report_buffer.bytes;
    Report *packet = &frame->report;
    memcpy(packet, raw, sizeof *packet);
    if (packet->command == CMD_EF) {
        stage_ef(packet);
        if (desktop_active == PATH_DIRECT_USB)
            forward_ef();
    } else if (packet->command == CMD_INPUT) {
        if (packet->type == INPUT_XINPUT) {
            if (desktop_active == PATH_DIRECT_USB) {
                XReport *short_packet = short_input(packet);
                /* The prefix puts the short report axes at an odd address. */
                filter_axes(short_packet->axes, axis_mode);
                send_xinput((u8 *)short_packet, XINPUT_SIZE);
            } else
                stage_xinput(short_input(packet));
        } else if (packet->type == INPUT_FORGET_PEER) {
            if (app_config.mode == MODE_RADIO)
                app_config.forget_peer = 1;
        } else if (packet->type == INPUT_FULL) {
            const FullInput *p = (const FullInput *)packet->payload;
            u8 groups = p->groups;
            if (desktop_active == PATH_DIRECT_USB) {
                if (groups & GROUP_GAMEPAD)
                    send_gamepad(p);
                update_desktop(p, groups);
            } else
                stage_ee(frame_report());
        } else if (packet->type == INPUT_USB_PULLUP) {
            if (report_buffer.frame.report.value == 0)
                set_usb_pullup(0);
            else
                set_usb_pullup(1);
        } else if (packet->type == INPUT_AXIS_MODE) {
            if (desktop_active == PATH_DIRECT_USB)
                axis_mode = report_buffer.frame.report.value;
            else if (app_config.mode == MODE_RADIO)
                queue_command(&radio_command_queue, frame_report()->bytes, REPORT_SIZE);
        }
    } else if (desktop_active == PATH_DIRECT_USB) {
        u8 copy[REPORT_SIZE];
        memcpy(copy, packet->bytes, REPORT_SIZE);
        send_controller(copy, REPORT_SIZE);
    } else if (app_config.mode == MODE_RADIO)
        queue_command(&radio_command_queue, packet->bytes, REPORT_SIZE);
}

_attribute_ram_code_sec_ int parse_input(void)
{
    const u8 *raw = uart_rx_frame.payload;
    const bool synced = raw[0] == SYNC_FIRST && raw[1] == SYNC_SECOND;
    if (!synced || !valid_report_length(uart_rx_frame.n) ||
        report_checksum(raw) != raw[REPORT_SIZE - 1])
        return 0;

    memcpy(last_uart_input, raw, REPORT_SIZE);
    dispatch_report(raw);
    memset(frame_report(), 0, REPORT_SIZE);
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
        msg[REPORT_SIZE - 1] = report_checksum(msg);
        uart_reply(REPORT_SIZE, msg);
        queue_pop(&uart_reply_queue);
    } else if (uart_reply_pending == 1) {
        uart_reply_pending = 0;
        uart_reply(REPORT_SIZE, uart_reply_buffer);
    }
}

_attribute_ram_code_sec_ void uart_irq(void)
{
    if (reg_uart_status1 & FLD_UART_TX_DONE)
        uart_clr_tx_done();
    if (reg_dma_rx_rdy0 & FLD_DMA_IRQ_UART_RX) {
        parse_input();
        memset(uart_rx_frame.payload, 0, uart_rx_frame.n);
        uart_rx_frame.n = 0;
        reg_dma_rx_rdy0 = FLD_DMA_IRQ_UART_RX;
    }
    if (uart_is_parity_error())
        uart_clear_parity_error();
}

void reset_queues(void)
{
    queue_reset(&radio_command_queue);
    queue_reset(&uart_reply_queue);
}

int report_changed(const u8 *report, u8 n)
{
    return update_report_cache(last_radio_report, &last_report_length, report, n);
}
