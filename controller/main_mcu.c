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

/* The main MCU takes one report each time its receive line goes idle, so a
 * report needs the line to itself and a pause after it. */
enum {
    UART_TX_SLOTS = 4,
    UART_REPORT_US = REPORT_SIZE * 10 * 1000000 / MAIN_MCU_BAUD + 1,
    UART_IDLE_US = 40
};

UartReport uart_rx_frame;
static UartReport uart_tx_frame;
/* Separate the latest UART state from the report accepted by EP1. */
static XReport last_xinput_report, pending_xinput_report;
static u8 xinput_pending, xinput_valid, xinput_seen;
u8 last_report_length;
/* A single UART interrupt can invalidate a foreground packet copy. */
volatile u8 uart_revision;

static Command command_storage[COMMAND_SLOTS];
Queue radio_command_queue = QUEUE_INIT(command_storage);

/* Reports waiting for the line, and when the one on it started. */
static u8 uart_tx_storage[UART_TX_SLOTS][REPORT_SIZE];
static Queue uart_tx_queue = QUEUE_INIT(uart_tx_storage);
static u32 uart_tx_start;
static u8 uart_tx_busy;
STATIC_ASSERT(uart_tx_slots, IS_POWER_OF_TWO(UART_TX_SLOTS));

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

static int uart_line_free(void)
{
    if (uart_tx_busy && clock_time_exceed(uart_tx_start, UART_REPORT_US + UART_IDLE_US))
        uart_tx_busy = 0;
    return !uart_tx_busy;
}

int uart_reply_ready(void)
{
    return !queue_size(&uart_tx_queue) && uart_line_free();
}

static void uart_start(const u8 *report)
{
    uart_tx_frame.n = REPORT_SIZE;
    memcpy(uart_tx_frame.payload, report, REPORT_SIZE);
    uart_send_dma((u8 *)&uart_tx_frame);
    uart_tx_start = clock_time();
    uart_tx_busy = 1;
}

/* Send one report to the main MCU, now or once the line is free. A report
 * that finds the queue full is dropped. */
_attribute_ram_code_sec_ void uart_reply(const u8 *report)
{
    if (!queue_size(&uart_tx_queue) && uart_line_free())
        uart_start(report);
    else
        queue_push(&uart_tx_queue, report, REPORT_SIZE);
}

void service_uart(void)
{
    const u8 *report = queue_front(&uart_tx_queue);
    if (report && uart_line_free()) {
        uart_start(report);
        queue_pop(&uart_tx_queue);
    }
}

/* Called with UART interrupts excluded (or from its IRQ). A powered-down
 * endpoint returns success without transmitting, so don't retire it there. */
static inline __attribute__((always_inline)) void try_xinput(void)
{
    if (!reg_usb_host_conn || (reg_irq_src & FLD_IRQ_USB_PWDN_EN)) {
        xinput_valid = 0;
        xinput_pending = xinput_seen;
        return;
    }
    if (xinput_pending && send_xinput((u8 *)&pending_xinput_report, XINPUT_SIZE)) {
        last_xinput_report = pending_xinput_report;
        xinput_valid = 1;
        xinput_pending = 0;
    }
}

/* A bus reset clears the endpoint even if the cable remains plugged in. */
void reset_gamepad_delivery(void)
{
    u8 irq = irq_disable();
    xinput_valid = 0;
    xinput_pending = xinput_seen;
    irq_restore(irq);
}

void service_gamepad(void)
{
    u8 irq = irq_disable();
    if (desktop_active == PATH_DIRECT_USB)
        try_xinput();
    else {
        xinput_pending = 0;
        xinput_valid = 0;
        xinput_seen = 0;
    }
    irq_restore(irq);
}

static inline __attribute__((always_inline)) void stage_gamepad(const XReport *report, bool force)
{
    pending_xinput_report = *report;
    xinput_seen = 1;
    xinput_pending = force || !xinput_valid ||
                     memcmp(&last_xinput_report, report, XINPUT_SIZE) != 0;
    try_xinput();
}

static void send_gamepad(const FullInput *p)
{
    XReport report = xinput_report(p);
    filter_axes(report.axes, stick_resolution);
    stage_gamepad(&report, false);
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
                stage_gamepad(short_packet, true);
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
    if (!synced || uart_rx_frame.n != REPORT_SIZE || report_checksum(raw) != raw[REPORT_SIZE - 1])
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
