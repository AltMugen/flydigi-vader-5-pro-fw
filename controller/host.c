/* Transport selection and the output reports of the USB host. */
#include <string.h>
#include "driver.h"
#include "host.h"
#include "main_mcu.h"
#include "usb_hid.h"
#include "settings.h"
#include "repeat_tick.h"
#include "pins.h"

static DesktopPath previous_path = PATH_UNSET;

static u8 repeat_counter, output_flags;
static u32 repeat_time;

static u8 output_copy[REPORT_SIZE];
static u32 output_start_tick;

DesktopPath desktop_active = PATH_STARTUP;

enum { OUTPUT_TIMED = BIT(4), OUTPUT_TIMEOUT_MS = 50 };

/* CMD_HAPTIC_MODE fields as the main MCU reads them. An override lasts until
 * the host stops streaming; channels 0 to 2 are the left, right or both
 * trigger motors and GRIP_CHANNEL adds the same three for the grips. */
enum {
    AREA_OVERRIDE = 1,
    CHANNEL_BOTH = 2,
    GRIP_CHANNEL = 0x10,
    GRIP_STREAM = 2,
    TRIGGER_STREAM = 3,
    HAPTIC_STREAM_LENGTH = 27
};

_attribute_ram_code_sec_ void desktop_timer(void)
{
    if (desktop_active != PATH_DIRECT_USB)
        return;
    if (!desktop_empty(&desktop_held) && clock_time_exceed(last_desktop_tick, DESKTOP_RELEASE_US)) {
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

void track_output(const u8 *p, u32 len)
{
    const Report *report = (const Report *)p;
    if ((u8)len < REPORT_SIZE || !report || report->sync[0] != SYNC_FIRST ||
        report->sync[1] != SYNC_SECOND)
        return;
    if (report->command == CMD_HAPTIC_STREAM) {
        if (report->output.length == HAPTIC_STREAM_LENGTH) {
            output_flags |= OUTPUT_TIMED;
            output_start_tick = clock_time();
        }
    } else if (report->command == CMD_HAPTIC_MODE && report->output.length > 4 &&
               report->output.length < 30 && report->output.area == AREA_OVERRIDE) {
        /* Remember which motors the host has switched to streaming. */
        u8 channel = report->output.channel;
        if (channel > CHANNEL_BOTH &&
            (channel < GRIP_CHANNEL || channel > GRIP_CHANNEL + CHANNEL_BOTH))
            return;
        u8 mask = (channel & 0x0f) + 1;
        u8 stream_mode = TRIGGER_STREAM;
        if (channel >= GRIP_CHANNEL) {
            mask <<= 2;
            stream_mode = GRIP_STREAM;
        }
        if (report->output.mode == stream_mode)
            output_flags |= mask;
        else
            output_flags &= ~mask;
    }
}

void expire_output(void)
{
    /* When the stream stops arriving, the streaming flags are dropped too. */
    if ((output_flags & OUTPUT_TIMED) &&
        clock_time_exceed(output_start_tick, OUTPUT_TIMEOUT_MS * 1000))
        output_flags = 0;
}

int output_active(void)
{
    return output_flags != 0;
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
                if (!uart_reply_ready()) {
                    repeat_counter = REPEAT_TICKS;
                    return;
                }
                repeat_counter = 0;
                if (app_config.output_repeats != REPEAT_CONTINUOUS)
                    --app_config.output_repeats;
                uart_reply(output_copy);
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
    if (!gpio_read(RADIO_SELECT_PIN)) {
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
            start_reboot();
        previous_path = desktop_active;
    }
}
