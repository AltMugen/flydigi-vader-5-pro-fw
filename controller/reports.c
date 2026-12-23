/* EE/EF report caches and host output reports. */
#include <string.h>
#include "driver.h"
#include "irq.h"
#include "reports.h"
#include "host.h"
#include "main_mcu.h"
#include "usb_device.h"
#include "test_mode.h"
#include "settings.h"

static union {
    u8 bytes[REPORT_SIZE];
    ModeRequest mode;
    Report report;
} host_frame;

u8 stick_resolution = 2;

/* Report state shared between UART reception and radio transmission. */
static ReportCache dinput_cache, ee_cache;
u16 report_timeout;

_attribute_ram_code_sec_ void decay(void)
{
    if (report_timeout && --report_timeout == 0)
        last_report_length = 0;
}

_attribute_ram_code_sec_ void stage_dinput(const Report *p)
{
    dinput_cache.report = *p;
    dinput_cache.pending = 1;
}

_attribute_ram_code_sec_ void stage_ee(const Report *packet)
{
    const FullInput *in = &packet->input;
    Report *report = &ee_cache.report;
    FullInput *out = &report->input;
    u8 flags = in->groups;
    u8 desktop_groups = flags & GROUP_DESKTOP;
    report->sync[0] = packet->sync[0];
    report->sync[1] = packet->sync[1];
    report->command = packet->command;
    out->type = INPUT_FULL;
    out->groups = desktop_groups | GROUP_GAMEPAD;
    if (flags & GROUP_GAMEPAD) {
        out->buttons = in->buttons;
        out->extra = in->extra;
        out->lt = in->lt;
        out->rt = in->rt;
        out->lx = in->lx;
        out->ly = in->ly;
        out->rx = in->rx;
        out->ry = in->ry;
    }
    if (desktop_groups) {
        if (flags & MOUSE) {
            out->mouse = in->mouse;
            out->dx = in->dx;
            out->dy = in->dy;
            out->extra = (out->extra & 255) | (in->extra & 0xff00);
        }
        if (flags & KEYBOARD) {
            out->mods = in->mods;
            for (size_t i = 0; i < sizeof out->key; i++)
                out->key[i] = in->key[i];
        }
        if (flags & CONSUMER)
            out->consumer = in->consumer;
        if (flags & SYSTEM)
            out->system = in->system;
    } else {
        clear_extra(out);
        out->extra &= 255;
    }
    ee_cache.pending = 1;
}

void report_version(void)
{
    VersionReply reply = {.sync = {0}};
    fill_version_reply(&reply, VERSION_CONTROLLER, RF_VERSION_LO, RF_VERSION_HI);
    send_controller((const u8 *)&reply, sizeof reply);
}

/* V2 is a latest-state command, not a stream. Three sends in a bounded
 * window protect a final zero without replaying it indefinitely. */
enum { V2_REPEATS = 3, V2_RETRY_US = 4000, V2_WINDOW_US = 30000 };
static Report v2_report;
static u32 v2_start, v2_last;
static u8 v2_remaining, v2_active;

static void remember_v2(const Report *report)
{
    v2_report = *report;
    v2_start = clock_time();
    v2_last = v2_start - V2_RETRY_US * (SYSTEM_CLOCK_HZ / 1000000);
    v2_remaining = V2_REPEATS;
    v2_active = 1;
    app_config.output_repeats = 0;
}

void service_vibration(void)
{
    if (desktop_active != PATH_DIRECT_USB) {
        v2_remaining = v2_active = 0;
        return;
    }
    if (v2_active && (!reg_usb_host_conn || (reg_irq_src & FLD_IRQ_USB_PWDN_EN)) &&
        (v2_report.bytes[4] || v2_report.bytes[5] ||
         v2_report.bytes[6] || v2_report.bytes[7])) {
        memset(v2_report.bytes + 4, 0, 4);
        v2_report.checksum = report_checksum(v2_report.bytes);
        remember_v2(&v2_report);
    }
    if (v2_remaining && clock_time_exceed(v2_start, V2_WINDOW_US))
        v2_remaining = 0;
    /* Avoid masking IRQs in the usual idle spin or before the next retry. */
    if (!v2_remaining || !clock_time_exceed(v2_last, V2_RETRY_US - 1))
        return;
    u8 irq = irq_disable();
    if (uart_reply_ready()) {
        uart_reply(v2_report.bytes);
        v2_last = clock_time();
        --v2_remaining;
    }
    irq_restore(irq);
}

void handle_output(const u8 *src, u32 len)
{
    u8 n = len;
    if (n > REPORT_SIZE)
        return;
    Report *report = &host_frame.report;
    u8 *p = host_frame.bytes;
    memcpy(p, src, n);
    if (!p[0] && p[1] == XINPUT_OUTPUT_SIZE) {
        report->sync[0] = SYNC_FIRST;
        report->sync[1] = SYNC_SECOND;
        report->command = CMD_XINPUT_RUMBLE;
        report->checksum = report_checksum(p);
        v2_remaining = v2_active = 0;
        remember_output(report, REPORT_SIZE);
        uart_reply(p);
    } else if (p[0] == SYNC_FIRST && p[1] == SYNC_SECOND) {
        if (report->command == CMD_MODE) {
            reply_test_mode(&host_frame.mode);
        } else if (report->command == CMD_VERSION) {
            report_version();
        } else {
            report->checksum = report_checksum(p);
            if (report->command == CMD_VIBRATION && n >= 8 && p[3] == 6)
                remember_v2(report);
            else
                uart_reply(p);
        }
    } else if (p[0] == 0xaa && p[1] == 0xab && p[2] == 17) {
        send_controller(p, REPORT_SIZE);
    }
    memset(p, 0, sizeof host_frame);
}

void clear_pending(void)
{
    dinput_cache.pending = 0;
    ee_cache.report.input.groups = GROUP_GAMEPAD;
    ee_cache.pending = 0;
}

void forward_dinput(void)
{
    send_controller(dinput_cache.report.bytes, REPORT_SIZE);
    dinput_cache.pending = 0;
}

/* Refresh only the stream already queued for this tick. With an empty
 * slot, interleave fresh EF samples with the latest gamepad state. */
ReportCache *select_report(const Packet *staged, u8 last_dinput)
{
    if (staged) {
        ReportCache *cache = staged->report.command == CMD_DINPUT ? &dinput_cache : &ee_cache;
        return cache->pending ? cache : NULL;
    }
    return dinput_cache.pending && !last_dinput ? &dinput_cache : &ee_cache;
}
