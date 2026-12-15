/* Legacy XInput and the EE/EF report caches. */
#include <string.h>
#include "driver.h"
#include "app.h"
#include "legacy.h"
#include "test_mode.h"

/* setup_usb calls init_input_state. The two legacy encoders stay in the report cache
 * RAM section without known callers. The active UART path uses XReport.
 * The extraNN suffix gives the offset in LegacyInput. */
typedef struct {
    u8 id, length, buttons_lo, buttons_hi, lt, rt;
    u8 lx[2], ly[2], rx[2], ry[2];
    /* The extension starts at byte 14, overlapping the standard report padding. */
    u8 extra28[3], extra04[4], extra16[4], extra38[2];
    u8 reserved[18];
} LegacyXInput;

STATIC_ASSERT(xinput_buffer_size, sizeof(LegacyXInput) == 45);
LegacyXInput xinput_packet;
LegacyInput controller_state;

/* handle_output accepts at most 32 bytes but clears all 45. */
union {
    u8 bytes[45];
    ModeRequest mode;
    Report report;
} host_frame;

static u8 short_command_packets[8][8];
Queue short_queue = QUEUE_INIT(short_command_packets);
u8 axis_mode = 2;

/* Report state shared between UART reception and radio transmission. */
static XReport xinput_packet_data;
static Report last_ef_report, ee_cache;
static u8 pending_xinput_report;
static u8 ee_group_mask;
static u8 ef_cache_pending;
static u8 ee_cache_pending;
u16 report_timeout;
static u8 pending_short;

_attribute_ram_code_sec_ void decay(void)
{
    if (report_timeout && --report_timeout == 0)
        last_report_length = 0;
}

_attribute_ram_code_sec_ void make_xinput(void)
{
    LegacyXInput *b = &xinput_packet;
    const LegacyInput *v = &controller_state;
    memset(b, 0, sizeof *b);
    b->length = XINPUT_SIZE;
    b->buttons_lo = v->buttons_lo;
    b->buttons_hi = v->buttons_hi;
    b->lt = v->lt;
    b->rt = v->rt;
    put_le16(b->lx, v->lx);
    put_le16(b->ly, v->ly);
    put_le16(b->rx, v->rx);
    put_le16(b->ry, v->ry);
}

_attribute_ram_code_sec_ void extend_xinput(void)
{
    LegacyXInput *b = &xinput_packet;
    const LegacyInput *v = &controller_state;
    for (size_t i = 0; i < sizeof b->extra28; i++)
        b->extra28[i] = v->extra28[i];
    for (size_t i = 0; i < sizeof b->extra04; i++)
        b->extra04[i] = v->extra04[i];
    for (size_t i = 0; i < sizeof b->extra16; i++)
        b->extra16[i] = v->extra16[i];
    for (size_t i = 0; i < sizeof b->extra38; i++)
        b->extra38[i] = v->extra38[i];
}

_attribute_ram_code_sec_ void stage_ef(const Report *p)
{
    last_ef_report = *p;
    ef_cache_pending = 1;
}

_attribute_ram_code_sec_ void stage_xinput(const XReport *p)
{
    xinput_packet_data = *p;
    pending_xinput_report = 1;
}

_attribute_ram_code_sec_ void stage_short(const u8 *p)
{
    memcpy(short_report, p, sizeof short_report);
    pending_short = 1;
}

_attribute_ram_code_sec_ void stage_ee(const Report *packet)
{
    const FullInput *in = &packet->input;
    FullInput *out = &ee_cache.input;
    u8 flags = in->groups;
    u8 desktop_groups = flags & GROUP_DESKTOP;
    ee_cache.sync[0] = packet->sync[0];
    ee_cache.sync[1] = packet->sync[1];
    ee_cache.command = packet->command;
    out->type = INPUT_FULL;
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
        ee_group_mask = desktop_groups;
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
        ee_group_mask = 0;
        clear_extra(out);
        out->extra &= 255;
    }
    ee_cache_pending = 1;
}

void report_mode(const ModeRequest *request)
{
    reply_test_mode(request);
}

void report_version(void)
{
    VersionReply reply = {.sync = {0}};
    fill_version_reply(&reply, VERSION_CONTROLLER, RF_VERSION_LO, RF_VERSION_HI);
    send_controller((const u8 *)&reply, sizeof reply);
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
        report->command = CMD_OUTPUT;
        report->checksum = report_checksum(p);
        remember_output(report, REPORT_SIZE);
        uart_reply(REPORT_SIZE, p);
    } else if (p[0] == SYNC_FIRST && p[1] == SYNC_SECOND) {
        if (report->command == CMD_MODE) {
            report_mode(&host_frame.mode);
        } else if (report->command == CMD_VERSION) {
            report_version();
        } else {
            report->checksum = report_checksum(p);
            uart_reply(REPORT_SIZE, p);
        }
    } else if (p[0] == 0xaa && p[1] == 0xab && p[2] == 17) {
        send_controller(p, REPORT_SIZE);
    }
    memset(p, 0, sizeof host_frame);
}

void request_reboot(void)
{
    start_reboot();
}

void init_input_state(void)
{
    reset_legacy_input(&controller_state, default_input_mode);
}

void clear_pending(void)
{
    ef_cache_pending = 0;
    pending_xinput_report = 0;
    pending_short = 0;
    ee_group_mask = 0;
    ee_cache_pending = 0;
}

void forward_ef(void)
{
    send_controller(last_ef_report.bytes, REPORT_SIZE);
    ef_cache_pending = 0;
}

/* An in-flight EF may be refreshed. Otherwise alternate EF with EE,
 * allowing a new EE to replace an already staged frame. */
_attribute_ram_code_sec_ void select_report(void)
{
    if (ef_cache_pending && (ef_in_flight || (!rf_tx_staged && !last_ef))) {
        tx.report = last_ef_report;
        ef_cache_pending = 0;
        if (!ef_in_flight) {
            ef_in_flight = 1;
            rf_tx_staged = 1;
        }
    } else if (!ef_in_flight && (!rf_tx_staged || ee_cache_pending)) {
        tx.report = ee_cache;
        tx.report.input.groups = ee_group_mask | GROUP_GAMEPAD;
        ee_cache_pending = 0;
        rf_tx_staged = 1;
    }
}
