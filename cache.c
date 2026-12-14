/* UART interrupts, XInput and the EE/EF report caches. */
#include <string.h>
#include "driver.h"
#include "app.h"

/* setup_usb calls init_input_state. The two legacy encoders stay in uart_irq's
 * RAM section without known callers. The active UART path uses XReport.
 * The extraNN suffix gives the offset in LegacyInput. */
typedef struct {
    u8 reset_prefix[4], extra04[4];
    u16 lx, ly, rx, ry;
    u8 extra16[4], reserved20[8], extra28[3];
    u8 reset_bytes[2];
    u16 reset_word;
    u8 reserved35;
    u8 lt, rt, extra38[2], buttons_lo, buttons_hi;
    u8 reserved42[2];
    u8 mode, reset_tail[12];
} LegacyInput;

typedef struct {
    u8 id, length, buttons_lo, buttons_hi, lt, rt;
    u8 lx[2], ly[2], rx[2], ry[2];
    /* The extension starts at byte 14, overlapping the standard report padding. */
    u8 extra28[3], extra04[4], extra16[4], extra38[2];
    u8 reserved[18];
} LegacyXInput;

typedef struct {
    u8 sync[2], command, length;
    u8 operation, power, channel;
} ModeRequest;

STATIC_ASSERT(xinput_buffer_size, sizeof(LegacyXInput) == 45);
STATIC_ASSERT(state_buttons, offsetof(LegacyInput, buttons_lo) == 40);
STATIC_ASSERT(state_tail, offsetof(LegacyInput, reset_tail) == 45 && sizeof(LegacyInput) == 57);

LegacyXInput xinput_packet;
LegacyInput controller_state;
u8 reserved_after_input_buffer[24];

/* handle_output accepts at most 32 bytes but clears all 45. */
union {
    u8 bytes[45];
    ModeRequest mode;
    Report report;
} host_frame;
u8 reserved_after_frame[46];
u16 stat_0x843ADA;

/* Report state shared between UART reception and radio transmission. */
static XReport xinput_packet_data;
Report ee_cache = {{0}};
static u8 pending_xinput_report;
u8 ee_group_mask = 0;
static u8 ef_cache_pending;
u8 ee_cache_pending = 0;
Command command_storage[COMMAND_SLOTS] = {};
u16 report_timeout = 0;
Command reply_storage[COMMAND_SLOTS] = {};
static u8 pending_short;

static void put_le16(u8 *dst, u16 value)
{
    dst[0] = value;
    dst[1] = value >> 8;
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

_attribute_ram_code_sec_ int send_xinput(const u8 *src, u8 n)
{
    if (reg_irq_src & FLD_IRQ_USB_PWDN_EN) {
        reg_usb_ep_ctrl(EP_XINPUT) = 0;
    } else if (!reg_usb_host_conn) {
        reg_usb_ep_ctrl(EP_XINPUT) = 0;
    } else {
        if (usbhw_is_ep_busy(EP_XINPUT))
            return 0;
        usbhw_reset_ep_ptr(EP_XINPUT);
        for (int i = 0; i < n; i++)
            usbhw_write_ep_data(EP_XINPUT, src[i]);
        usbhw_data_ep_ack(EP_XINPUT);
    }
    return 1;
}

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
    const FullInput *in = (const FullInput *)packet->payload;
    FullInput *out = (FullInput *)ee_cache.payload;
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
        if (flags & SYSTEM) {
            out->system.bits = in->system.bits;
            /* The original also copies the high system byte separately. */
            ee_cache.input.system.high = packet->input.system.high;
        }
    } else {
        ee_group_mask = 0;
        clear_extra(out, &ee_cache.input.system.high);
        out->extra &= 255;
    }
    ee_cache_pending = 1;
}

static int can_set_mode(u8 command)
{
    if (command == TONE_EXIT || command == TONE_SET || command == TONE_STOP)
        return 1;
    return 0;
}

void report_mode(const ModeRequest *request, u8 n)
{
    (void)n;
    u8 data[REPORT_SIZE] = {0};
    u8 power = 0, channel = 0;
    u8 ok = 0;
    const int command = request->operation;
    if (command >= TONE_EXIT && command <= TONE_QUERY && request->power < 64) {
        ok = 1;
        if (can_set_mode(command))
            ok = set_test_mode(command, request->power, request->channel);
    }

    read_mode(&power, &channel);
    data[0] = SYNC_FIRST;
    data[1] = SYNC_SECOND;
    data[2] = CMD_MODE;
    data[3] = 6;
    data[4] = ok;
    data[5] = app_config.mode == MODE_EMI;
    data[6] = power;
    data[7] = channel;
    data[8] = byte_sum(data + 2, 6);
    send_controller(data, REPORT_SIZE);
}

void report_version(const u8 *p, u8 n)
{
    (void)p;
    (void)n;
    u8 data[REPORT_SIZE] = {SYNC_FIRST, SYNC_SECOND, CMD_VERSION, 1};
    data[5] = 1;
    data[7] = RF_VERSION_LO;
    data[8] = RF_VERSION_HI;
    data[9] = byte_sum(data + 2, 7);
    send_controller(data, REPORT_SIZE);
}

void handle_output(const u8 *src, u32 len)
{
    u8 n = len;
    if (n > REPORT_SIZE)
        return;
    host_payload_length = n;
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
            report_mode(&host_frame.mode, n);
        } else if (report->command == CMD_VERSION) {
            report_version(p, n);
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
    LegacyInput *s = &controller_state;
    if (default_input_mode == 1)
        s->mode = 3;
    else if (!default_input_mode)
        s->mode = 0xa5;
    s->lx = 128;
    s->ly = 128;
    s->rx = 128;
    s->ry = 128;
    for (size_t i = 0; i < sizeof s->reset_prefix; i++)
        s->reset_prefix[i] = 0;
    s->lt = 0;
    s->rt = 0;
    for (size_t i = 0; i < sizeof s->reset_bytes; i++)
        s->reset_bytes[i] = 0;
    s->reset_word = 0;
    for (size_t i = 0; i < sizeof s->reset_tail; i++)
        s->reset_tail[i] = 0;
}

void clear_pending(void)
{
    ef_cache_pending = 0;
    pending_xinput_report = 0;
    pending_short = 0;
    ee_group_mask = 0;
    ee_cache_pending = 0;
}

u8 has_ef(void)
{
    return ef_cache_pending;
}

void clear_ef(void)
{
    ef_cache_pending = 0;
}

void forward_ef(void)
{
    send_controller(last_ef_report.bytes, REPORT_SIZE);
    ef_cache_pending = 0;
}
