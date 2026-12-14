/* UART interrupts, XInput and the EE/EF report caches. */
#include <string.h>
#include "driver.h"
#include "app.h"
#include "b80_registers.h"

u8 reserved_after_host_packet[46];
u16 stat_3ada;

static u8 pending7;

static inline void put_le16(u8 *dst, u16 value)
{
    dst[0] = value;
    dst[1] = value >> 8;
}

_attribute_ram_code_sec_ void uart_irq(void)
{
    if (UART_STATUS1 & 1)
        UART_STATE = 0x80;
    if (DMA_RX_READY & 1) {
        parse_input();
        memset(uart_in.payload, 0, uart_in.n);
        uart_in.n = 0;
        DMA_RX_READY = 1;
    }
    if (uart_is_parity_error())
        uart_clear_parity_error();
}

_attribute_ram_code_sec_ int usb_ep1(const u8 *src, u8 n)
{
    if (IRQ_SOURCE & 8) {
        USB_EP_CTRL(EP_XINPUT) = 0;
    } else {
        if (!USB_HOST_CONNECTED)
            USB_EP_CTRL(EP_XINPUT) = 0;
        else {
            if (USB_EP_CTRL(EP_XINPUT) & USB_EP_BUSY)
                return 0;
            USB_EP_PTR(EP_XINPUT) = 0;
            for (int i = 0; i < n; i++)
                USB_EP_DATA(EP_XINPUT) = src[i];
            USB_EP_CTRL(EP_XINPUT) = 1;
        }
    }
    return 1;
}

_attribute_ram_code_sec_ void decay(void)
{
    if (report_timer && --report_timer == 0)
        report_flag = 0;
}

_attribute_ram_code_sec_ void make_xinput(void)
{
    XInputBuffer *b = &xinput;
    const InputState *v = &input_state;
    memset(b, 0, sizeof *b);
    b->length = 20;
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
    XInputBuffer *b = &xinput;
    const InputState *v = &input_state;
    b->extra28[0] = v->extra28[0];
    b->extra28[1] = v->extra28[1];
    b->extra28[2] = v->extra28[2];
    b->extra04[0] = v->extra04[0];
    b->extra04[1] = v->extra04[1];
    b->extra04[2] = v->extra04[2];
    b->extra04[3] = v->extra04[3];
    b->extra16[0] = v->extra16[0];
    b->extra16[1] = v->extra16[1];
    b->extra16[2] = v->extra16[2];
    b->extra16[3] = v->extra16[3];
    b->extra38[0] = v->extra38[0];
    b->extra38[1] = v->extra38[1];
}

_attribute_ram_code_sec_ void stage_ef(const u8 *p)
{
    memcpy(ef_cache, p, REPORT_SIZE);
    ef_pending = 1;
}

_attribute_ram_code_sec_ void stage20(const u8 *p)
{
    memcpy(data20, p, 20);
    pending20 = 1;
}

_attribute_ram_code_sec_ void stage7(const u8 *p)
{
    memcpy(data7, p, 7);
    pending7 = 1;
}

_attribute_ram_code_sec_ void stage_ee(const u8 *src)
{
    const ReportFields *in = (const ReportFields *)(src + 3);
    ReportFields *out = (ReportFields *)(ee_cache + 3);
    u8 flags = in->flags;
    u8 extra = flags & GROUP_DESKTOP;
    ee_cache[0] = src[0];
    ee_cache[1] = src[1];
    ee_cache[2] = src[2];
    out->type = INPUT_FULL;
    if (flags & 1) {
        out->mask = in->mask;
        out->buttons = in->buttons;
        out->lt = in->lt;
        out->rt = in->rt;
        out->lx = in->lx;
        out->ly = in->ly;
        out->rx = in->rx;
        out->ry = in->ry;
    }
    if (extra) {
        ee_flags = extra;
        if (flags & 2) {
            out->extra = in->extra;
            out->extra_x = in->extra_x;
            out->extra_y = in->extra_y;
            out->buttons = (out->buttons & 255) | (in->buttons & 0xff00);
        }
        if (flags & 4) {
            out->values[0] = in->values[0];
            out->values[1] = in->values[1];
            out->values[2] = in->values[2];
            out->values[3] = in->values[3];
        }
        if (flags & 8)
            out->other = in->other;
        if (flags & 16) {
            out->ext = in->ext;
            ee_cache[30] = src[30];
        }
    } else {
        ee_flags = 0;
        clear_extra(out, (u8 *)((u32)ee_cache + 30));
        out->buttons &= 255;
    }
    ee_pending = 1;
}

void request_reboot(void)
{
    start_reboot();
}

void init_input_state(void)
{
    InputState *s = &input_state;
    if (default_input_mode == 1)
        s->mode = 3;
    else if (!default_input_mode)
        s->mode = 0xa5;
    s->lx = 128;
    s->ly = 128;
    s->rx = 128;
    s->ry = 128;
    s->unknown00[0] = 0;
    s->unknown00[1] = 0;
    s->unknown00[2] = 0;
    s->unknown00[3] = 0;
    s->lt = 0;
    s->rt = 0;
    s->unknown31[0] = 0;
    s->unknown31[1] = 0;
    s->unknown33 = 0;
    for (int i = 0; i < 12; i++)
        s->tail[i] = 0;
}

void clear_pending(void)
{
    ef_pending = 0;
    pending20 = 0;
    pending7 = 0;
    ee_flags = 0;
    ee_pending = 0;
}

u8 has_ef(void)
{
    return ef_pending;
}

void clear_ef(void)
{
    ef_pending = 0;
}

void forward_ef(void)
{
    send_other(ef_cache, REPORT_SIZE);
    ef_pending = 0;
}
