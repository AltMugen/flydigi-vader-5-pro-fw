/* EE/EF report caches and host output reports. */
#include <string.h>
#include "driver.h"
#include "reports.h"
#include "host.h"
#include "main_mcu.h"
#include "usb_device.h"
#include "test_mode.h"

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

void handle_output(const u8 *src, u32 len)
{
    if (len < offsetof(Report, command) + 1 || len > REPORT_SIZE)
        return;
    u8 n = len;
    Report *report = &host_frame.report;
    u8 *p = host_frame.bytes;
    memcpy(p, src, n);
    if (!p[0] && p[1] == XINPUT_OUTPUT_SIZE) {
        report->sync[0] = SYNC_FIRST;
        report->sync[1] = SYNC_SECOND;
        report->command = CMD_XINPUT_RUMBLE;
        report->checksum = report_checksum(p);
        remember_output(report, REPORT_SIZE);
        uart_reply(p);
    } else if (p[0] == SYNC_FIRST && p[1] == SYNC_SECOND) {
        if (report->command == CMD_MODE) {
            reply_test_mode(&host_frame.mode);
        } else if (report->command == CMD_VERSION) {
            report_version();
        } else {
            if (claims_v2(&report->vibration, n) && !is_v2(&report->vibration, n)) {
                memset(p, 0, sizeof host_frame);
                return;
            }
            if (is_v2(&report->vibration, n))
                app_config.output_repeats = 0;
            report->checksum = report_checksum(p);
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
