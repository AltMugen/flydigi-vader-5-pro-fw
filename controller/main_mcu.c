/* Parse UART input and dispatch controller reports. */
#include <string.h>
#include "driver.h"
#include "main_mcu.h"
#include "host.h"
#include "reports.h"
#include "usb_device.h"
#include "settings.h"
#include "report_cache.h"
#include "axes.h"
#include "pins.h"

enum { MAIN_MCU_BAUD = 1500000 };

UartReport uart_rx_frame;
static UartReport uart_tx_frame;
static XReport last_xinput_report;
u8 last_report_length;
/* A single UART interrupt can invalidate a foreground packet copy. */
volatile u8 uart_revision;

static Command command_storage[COMMAND_SLOTS];
Queue radio_command_queue = QUEUE_INIT(command_storage);

void configure_uart(void)
{
    uart_recbuff_init((u8 *)&uart_rx_frame, sizeof(uart_rx_frame));
    uart_gpio_set(MAIN_MCU_TX_PIN, MAIN_MCU_RX_PIN);
    uart_reset();
    uart_init_baudrate(MAIN_MCU_BAUD, SYSTEM_CLOCK_HZ, PARITY_NONE, STOP_BIT_ONE);
    uart_dma_enable(1, 1);
    reg_irq_mask |= FLD_IRQ_DMA_EN;
    reg_dma_rx_rdy0 = FLD_DMA_IRQ_UART_RX;
    reg_dma_chn_irq_msk |= FLD_DMA_IRQ_UART_RX;
    uart_mask_tx_done_irq_enable();
    uart_mask_error_irq_enable();
    reg_irq_mask |= FLD_IRQ_UART_EN;
}

_attribute_ram_code_sec_ void uart_reply(u8 size, const void *data)
{
    uart_tx_frame.n = size;
    memcpy(uart_tx_frame.payload, data, size);
    uart_send_dma((u8 *)&uart_tx_frame);
}

static void send_gamepad(const FullInput *p)
{
    XReport report = xinput_report(p);
    filter_axes(report.axes, stick_resolution);
    if (memcmp(&last_xinput_report, &report, XINPUT_SIZE) != 0) {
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
            wheel = (s8)scroll;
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
    if (packet->command == CMD_DINPUT) {
        stage_dinput(packet);
        if (desktop_active == PATH_DIRECT_USB)
            forward_dinput();
    } else if (packet->command == CMD_INPUT) {
        if (packet->type == INPUT_XINPUT) {
            /* The radio carries gamepad state only in full input reports. */
            if (desktop_active == PATH_DIRECT_USB) {
                XReport *short_packet = &packet->short_input.pad;
                filter_axes(short_packet->axes, stick_resolution);
                send_xinput((u8 *)short_packet, XINPUT_SIZE);
            }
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
            usb_dp_pullup_en(packet->value != 0);
        } else if (packet->type == INPUT_STICK_BITS) {
            if (desktop_active == PATH_DIRECT_USB)
                stick_resolution = packet->value;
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

    Report packet;
    memcpy(packet.bytes, raw, REPORT_SIZE);
    dispatch_report(&packet);
    ++uart_revision;
    return 1;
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
}

int report_changed(const u8 *report, u8 n)
{
    return update_report_cache(&last_report_length, report, n);
}
