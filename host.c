/* UART setup, axis limits and timed USB reports. */
#include <stdlib.h>
#include <string.h>
#include "gpio.h"
#include "uart.h"
#include "timer.h"
#include "app.h"

u8 uart_status = 0;
u32 last_desktop_tick = 0;
u8 last_uart_input[REPORT_SIZE] = {0};
FullInput desktop_input = {.type = 0};
static u8 output_copy[REPORT_SIZE] = {0};
u8 desktop_dirty_mask = 0;
static u32 output_start_tick = 0;

u8 desktop_active = PATH_STARTUP;

enum { OUTPUT_TIMED = BIT(4), REPEAT_CONTINUOUS = 0xff };

typedef struct {
    u16 mask, limit;
} AxisMode;

static const AxisMode axis_modes[6] = {{0xffc0, 0x7fc0}, {0xff00, 0x7f00}, {0xffc0, 0x7fc0},
                                       {0xfff0, 0x7fd0}, {0xff80, 0x7f80}, {0xffe0, 0x7fc0}};

_attribute_ram_code_sec_ void filter_axes(u16 *axis, int mode)
{
    if (!axis)
        return;
    int idx = mode;
    if ((u8)(mode - 1) > 4)
        idx = 2;
    u16 mask = axis_modes[idx].mask;
    u16 limit = axis_modes[idx].limit;
    for (int i = 0; i < 4; i++) {
        s16 raw = axis[i];
        u16 value = abs(raw) & mask;
        axis[i] = raw > 0 ? value : -value;
        if ((s16)axis[i] >= limit)
            axis[i] = 32767;
        else if ((s16)axis[i] <= -limit)
            axis[i] = -32768;
    }
}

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
        u8 group = masks[index];
        if (!(desktop_dirty_mask & group))
            continue;
        int ok = 0;
        switch (index) {
            case SLOT_KEYBOARD: {
                u8 keys[USB_KEY_COUNT] = {0};
                for (size_t key = 0; key < sizeof desktop_input.key; key++)
                    keys[key] = desktop_input.key[key];
                ok = send_keyboard(desktop_input.mods, keys);
                break;
            }
            case SLOT_CONSUMER:
                ok = send_consumer(desktop_input.consumer);
                break;
            case SLOT_SYSTEM:
                ok = send_system(desktop_input.system.bits);
                break;
            case SLOT_MOUSE:
                if (!send_mouse(desktop_input.mouse, desktop_input.dx, desktop_input.dy, wheel))
                    return;
                wheel = 0;
                ok = 1;
                break;
        }
        if (!ok)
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
    if ((u8)len < REPORT_SIZE || !p || p[0] != SYNC_FIRST || p[1] != SYNC_SECOND)
        return;
    if (p[2] == 0x57) {
        if (p[3] == 27) {
            output_flags |= OUTPUT_TIMED;
            output_start_tick = clock_time();
        }
    } else if (p[2] == 0x53 && p[3] > 4 && p[3] < 30 && p[4] == 1) {
        u8 mask, state;
        switch (p[5]) {
            case 0:
                mask = 1;
                state = 3;
                break;
            case 1:
                mask = 2;
                state = 3;
                break;
            case 2:
                mask = 3;
                state = 3;
                break;
            case 16:
                mask = 4;
                state = 2;
                break;
            case 17:
                mask = 8;
                state = 2;
                break;
            case 18:
                mask = 12;
                state = 2;
                break;
            default:
                return;
        }
        if (p[6] == state)
            output_flags |= mask;
        else
            output_flags &= ~mask;
    }
}

void expire_output(void)
{
    if ((output_flags & OUTPUT_TIMED) && clock_time_exceed(output_start_tick, 50 * 1000))
        output_flags = 0;
}

int output_active(const u8 *p, u32 len)
{
    (void)p;
    (void)len;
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

void remember_output(const u8 *p, u8 n)
{
    if (!p[3] && !p[4])
        app_config.output_repeats = 2;
    else
        app_config.output_repeats = REPEAT_CONTINUOUS;
    memcpy(output_copy, p, n);
}

void repeat_output(void)
{
    if (output_flags) {
        if (app_config.output_repeats)
            app_config.output_repeats = 0;
        repeat_counter = 0;
    } else if (clock_time_exceed(repeat_time, 10 * 1000)) {
        repeat_time = clock_time();
        if (app_config.output_repeats) {
            if (++repeat_counter >= 5) {
                repeat_counter = 0;
                if (app_config.output_repeats != REPEAT_CONTINUOUS)
                    --app_config.output_repeats;
                uart_reply(REPORT_SIZE, output_copy);
            }
        } else
            repeat_counter = 0;
    }
}
