/* UART setup, transport selection and timed USB reports. */
#include <string.h>
#include "driver.h"
#include "feedback.h"
#include "app.h"

static DesktopPath previous_path = PATH_UNSET;

static u8 repeat_counter, output_flags;
static u32 repeat_time;

u8 uart_status;
u8 last_uart_input[REPORT_SIZE];
static u8 output_copy[REPORT_SIZE];
static u32 output_start_tick;

DesktopPath desktop_active = PATH_STARTUP;

enum { OUTPUT_TIMED = BIT(4), OUTPUT_TIMEOUT_MS = 50 };

_attribute_ram_code_sec_ void desktop_timer(void)
{
    if (desktop_active != PATH_DIRECT_USB)
        return;
    if (!desktop_empty(&desktop_held) && clock_time_exceed(last_desktop_tick, 200 * 1000)) {
        clear_desktop(&desktop_held);
        stage_desktop(&desktop_held, &desktop_reported, &desktop_input, &desktop_dirty_mask);
    }
    if (!desktop_dirty_mask)
        return;
    int pos = next_desktop;
    for (u8 i = 0; i < DESKTOP_SLOTS; i++, pos++) {
        u8 index = pos & (DESKTOP_SLOTS - 1);
        u8 group = group_masks[index];
        if (!(desktop_dirty_mask & group))
            continue;
        if (!send_hid_slot(index))
            return;
        desktop_dirty_mask &= ~group;
        next_desktop = (index + 1) & (DESKTOP_SLOTS - 1);
        record_desktop(index, &desktop_input, &desktop_reported);
        return;
    }
}

void set_usb_pullup(int on)
{
    usb_dp_pullup_en(on);
}

void track_output(const u8 *p, u32 len)
{
    const Report *report = (const Report *)p;
    if ((u8)len < REPORT_SIZE || !report ||
        report->sync[0] != SYNC_FIRST || report->sync[1] != SYNC_SECOND)
        return;
    if (report->command == CMD_OUTPUT_TIMED) {
        if (report->output.length == 27) {
            output_flags |= OUTPUT_TIMED;
            output_start_tick = clock_time();
        }
    } else if (report->command == CMD_OUTPUT_STATE && report->output.length > 4 &&
               report->output.length < 30 && report->output.operation == 1) {
        /* Each pair has three targets: first, second or both. */
        u8 target = report->output.target;
        if (target > 2 && (target < 0x10 || target > 0x12))
            return;
        u8 mask = (target & 0x0f) + 1;
        u8 active_state = 3;
        if (target >= 0x10) {
            mask <<= 2;
            active_state = 2;
        }
        if (report->output.state == active_state)
            output_flags |= mask;
        else
            output_flags &= ~mask;
    }
}

void expire_output(void)
{
    /* Timing out a 0x57 command clears the 0x53 flags too. */
    if ((output_flags & OUTPUT_TIMED) &&
        clock_time_exceed(output_start_tick, OUTPUT_TIMEOUT_MS * 1000))
        output_flags = 0;
}

int output_active(void)
{
    return output_flags != 0;
}

void configure_uart(void)
{
    uart_recbuff_init((u8 *)&uart_rx_frame, sizeof(uart_rx_frame));
    uart_gpio_set(GPIO_PA6, GPIO_PA7);
    uart_reset();
    uart_init_baudrate(1500000, SYSTEM_CLOCK_HZ, PARITY_NONE, STOP_BIT_ONE);
    uart_dma_enable(1, 1);
    reg_irq_mask |= FLD_IRQ_DMA_EN;
    reg_dma_rx_rdy0 = FLD_DMA_IRQ_UART_RX;
    reg_dma_chn_irq_msk |= FLD_DMA_IRQ_UART_RX;
    uart_mask_tx_done_irq_enable();
    uart_mask_error_irq_enable();
    reg_irq_mask |= FLD_IRQ_UART_EN;
    uart_status = 0;
    uart_reply_pending = 0;
}

/* When both motors stop, send two more copies of the stop report. */
void remember_output(const Report *p, u8 n)
{
    if (!p->rumble.low_frequency && !p->rumble.high_frequency)
        app_config.output_repeats = STOP_REPEATS;
    else
        app_config.output_repeats = REPEAT_CONTINUOUS;
    memcpy(output_copy, p->bytes, n);
}

void repeat_output(void)
{
    if (output_flags) {
        if (app_config.output_repeats)
            app_config.output_repeats = 0;
        repeat_counter = 0;
    } else if (repeat_tick_elapsed(&repeat_time)) {
        if (app_config.output_repeats) {
            if (++repeat_counter >= REPEAT_TICKS) {
                repeat_counter = 0;
                if (app_config.output_repeats != REPEAT_CONTINUOUS)
                    --app_config.output_repeats;
                uart_reply(REPORT_SIZE, output_copy);
            }
        } else
            repeat_counter = 0;
    }
}

void select_direct(void)
{
    desktop_active = PATH_DIRECT_USB;
    if (app_config.mode != MODE_EMI)
        app_config.mode = MODE_USB;
}

void update_path(void)
{
    if (app_config.mode == MODE_EMI)
        return;
    if (!gpio_read(GPIO_PB6)) {
        if ((reg_usb_host_conn & BIT(7)) && (reg_irq_src & FLD_IRQ_USB_PWDN_EN) &&
            (reg_usb_mdev & BIT(2))) {
            if (desktop_active != PATH_USB_IRQ) {
                desktop_active = PATH_USB_IRQ;
                app_config.mode = MODE_RADIO;
            }
        }
    } else if (desktop_active != PATH_GPIO) {
        desktop_active = PATH_GPIO;
        app_config.mode = MODE_RADIO;
    }
    if (previous_path != desktop_active) {
        if (previous_path == PATH_DIRECT_USB)
            request_reboot();
        previous_path = desktop_active;
    }
}
