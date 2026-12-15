/* Parse UART input and dispatch controller reports. */
#include "timer.h"
#include "uart.h"
#include "app.h"
#include "tx.h"
#include "report_cache.h"
#include "axes.h"
#include <stdbool.h>
#include <string.h>

static XReport last_xinput_report;
u8 short_report[7];
u8 last_report_length;
/* A single UART interrupt can invalidate a foreground packet copy. */
volatile u8 uart_revision;

u8 default_input_mode = 1;

static Command command_storage[COMMAND_SLOTS];
static Command reply_storage[COMMAND_SLOTS];
static Queue uart_reply_queue = QUEUE_INIT(reply_storage);
Queue radio_command_queue = QUEUE_INIT(command_storage);

static void send_gamepad(const FullInput *p)
{
    XReport report = xinput_report(p);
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
    u8 high = p->system.high;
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

static void dispatch_report(Report *packet)
{
    if (packet->command == CMD_EF) {
        stage_ef(packet);
        if (desktop_active == PATH_DIRECT_USB)
            forward_ef();
    } else if (packet->command == CMD_INPUT) {
        if (packet->type == INPUT_XINPUT) {
            if (desktop_active == PATH_DIRECT_USB) {
                XReport *short_packet = &packet->short_input.pad;
                filter_axes(short_packet->axes, axis_mode);
                send_xinput((u8 *)short_packet, XINPUT_SIZE);
            } else
                stage_xinput(&packet->short_input.pad);
        } else if (packet->type == INPUT_FORGET_PEER) {
            if (app_config.mode == MODE_RADIO)
                app_config.forget_peer = 1;
        } else if (packet->type == INPUT_FULL) {
            const FullInput *p = &packet->input;
            u8 groups = p->groups;
            if (desktop_active == PATH_DIRECT_USB) {
                if (groups & GROUP_GAMEPAD)
                    send_gamepad(p);
                update_desktop(p, groups);
            } else
                stage_ee(packet);
        } else if (packet->type == INPUT_USB_PULLUP) {
            set_usb_pullup(packet->value != 0);
        } else if (packet->type == INPUT_AXIS_MODE) {
            if (desktop_active == PATH_DIRECT_USB)
                axis_mode = packet->value;
            else if (app_config.mode == MODE_RADIO)
                queue_command(&radio_command_queue, packet->bytes, REPORT_SIZE);
        }
    } else if (desktop_active == PATH_DIRECT_USB) {
        send_controller(packet->bytes, REPORT_SIZE);
    } else if (app_config.mode == MODE_RADIO)
        queue_command(&radio_command_queue, packet->bytes, REPORT_SIZE);
}

_attribute_ram_code_sec_ int parse_input(void)
{
    const u8 *raw = uart_rx_frame.payload;
    const bool synced = raw[0] == SYNC_FIRST && raw[1] == SYNC_SECOND;
    if (!synced || uart_rx_frame.n != REPORT_SIZE ||
        report_checksum(raw) != raw[REPORT_SIZE - 1])
        return 0;

    memcpy(last_uart_input, raw, REPORT_SIZE);
    Report packet;
    memcpy(packet.bytes, raw, REPORT_SIZE);
    dispatch_report(&packet);
    ++uart_revision;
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
    return update_report_cache(&last_report_length, report, n);
}
