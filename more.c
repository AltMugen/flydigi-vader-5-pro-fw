/* Stock routines manually reconstructed with Ghidra guidance.
 * Each entry is checked in the final ELF against the original TC32 image.
 */
#include "platform.h"
#include "b80_registers.h"
#include "protocol.h"

extern int power_state;
extern volatile u32 last_tick;
extern u16 bad_frames;
extern u8 handshake, emi_state[3], receive_buffer[64];
extern void rf_mode_init(void), rf_set_pri_2M_mode(void), rf_set_tx_rx_off(void);
extern void rf_rx_buffer_set(u8 *, unsigned, unsigned);
extern void configure_timing_b0(void), configure_timing_a4(void);
extern void rf_set_channel_singletone(signed char ch);
extern void rf_set_power_level_index_singletone(u8 p);
extern void track_output(const u8 *, u32), handle_output(const u8 *, u32);
extern void advance_handshake(void);
extern int output_active(const u8 *, u32);

FN(start_rx)
void start_rx(u32 now, u32 wait)
{
    REG8(0x800f00) = 0x80;
    RF_WAIT_TICKS = wait - 1;
    RF_START_TICK = now;
    RF_LL_CTRL3 |= 4;
    REG16(0x800f00) = 0x3f86;
}

FN(power_tick)
void power_tick(void)
{
    u32 previous = last_tick;
    if (SYSTEM_TICK - previous > TICKS_MS(2000)) {
        last_tick = SYSTEM_TICK;
        power_state = 1;
    }
}

FN(power_change)
void power_change(void)
{
    if (power_state == 1)
        power_state = 0;
    else
        power_state = 2;
}

FN(frame_sum)
void frame_sum(u8 *frame)
{
    short end = frame[4] - 1;
    u8 i = 0;
    u8 sum = 0;
    for (; i < end; i++)
        sum += frame[5 + i];
    frame[5 + end] = sum;
}

FN(verify_frame)
int verify_frame(u8 *frame)
{
    short end = frame[4] - 1;
    u8 i = 0;
    if (frame[4] > 2) {
        u8 sum = 0;
        for (; i < end; i++)
            sum += frame[5 + i];
        if (sum != frame[5 + end]) {
            ++bad_frames;
            return 1;
        }
    }
    return 0;
}

FN(radio_init)
void radio_init(void)
{
    rf_mode_init();
    rf_set_pri_2M_mode();
    REG16(0x800f06) = 0;
    REG8(0x800f0c) = 0x54;
    REG16(0x800f0e) = 0;
    REG8(0x800f04) = 0x70;
    REG8(0x800f10) = 0;
    power_state = 0;
    last_tick = SYSTEM_TICK | 1;
    configure_timing_b0();
    REG8(0x801229) &= ~1;
    configure_timing_a4();
    REG8(0x801229) &= ~2;
    DMA_ENABLE |= 12;
    rf_rx_buffer_set(receive_buffer, 64, 0);
    REG8(0x800405) = (REG8(0x800405) & ~7) | 5;
    REG8(0x800420) = 38;
    REG8(0x800402) = 68;
    rf_set_tx_rx_off();
    (void)IRQ_ENABLE;
    IRQ_ENABLE = 0;
    IRQ_SOURCE = ~0u;
    RF_IRQ_STATUS = 0xffff;
    IRQ_MASK |= 0x2000;
    RF_IRQ_MASK &= 0xc000;
    RF_IRQ_MASK |= 0x407;
    (void)IRQ_ENABLE;
    IRQ_ENABLE = 1;
}

FN(usb_ep1)
int usb_ep1(const u8 *src, u8 n)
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

/* Only the fields observed in these two routines are named.
 * The offsets of the unknown extension fields refer to the input state.
 * The report begins with 20 bytes, but the allocated buffer is larger.
 */
typedef struct {
    u8 unknown00[4], extra04[4];
    u16 lx, ly, rx, ry;
    u8 extra16[4], unknown20[8], extra28[3], unknown31[2];
    u16 unknown33;
    u8 unknown35;
    u8 lt, rt, extra38[2], buttons_lo, buttons_hi;
    u8 unknown42[2], mode, tail[12];
} InputState;

typedef struct {
    u8 id, length, buttons_lo, buttons_hi, lt, rt;
    u8 lx[2], ly[2], rx[2], ry[2];
    u8 extra28[3], extra04[4], extra16[4], extra38[2];
    u8 tail[18];
} XInputBuffer;

typedef char check_report_size[sizeof(XInputBuffer) == 45 ? 1 : -1];
typedef char check_state_buttons[__builtin_offsetof(InputState, buttons_lo) == 40 ? 1 : -1];
extern InputState input_state __attribute__((aligned(4)));
extern XInputBuffer xinput __attribute__((aligned(4)));

static inline void put_le16(u8 *dst, u16 value)
{
    dst[0] = value;
    dst[1] = value >> 8;
}

FN(make_xinput)
void make_xinput(void)
{
    XInputBuffer *b = &xinput;
    const InputState *v = &input_state;
    __builtin_memset(b, 0, sizeof *b);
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

FN(extend_xinput)
void extend_xinput(void)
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

FN(single_tone)
void single_tone(u8 level, signed char channel)
{
    rf_set_channel_singletone(channel);
    RF_LL_CTRL0 = 0x45;
    rf_set_power_level_index_singletone(level);
}

FN(route_report)
void route_report(u8 *p, u32 len)
{
    if (len > 1 && p) {
        if (p[0] == 0x5a && p[1] == 0xa5)
            track_output(p, len);
        else if (!p[0] && p[1] == 8 && output_active(p, len))
            return;
    }
    handle_output(p, len);
}

FN(link_ack)
void link_ack(u8 *p)
{
    if (*p == 0xab) {
        if (handshake == 17)
            handshake = 1;
        else if (handshake == 2)
            advance_handshake();
    }
}

FN(read_mode)
void read_mode(u8 *a, u8 *b)
{
    *a = emi_state[2];
    *b = emi_state[1];
}

/* Each timing field is split into a low byte and a shared control byte. */
static inline void timing_pair(u32 addr, u8 value)
{
    REG8(addr) = value;
    REG8(addr + 1) &= ~1;
}

FN(configure_timing_b0)
void configure_timing_b0(void)
{
    REG8(0x801284) = (REG8(0x801284) & 0x87) | 0x30;
    timing_pair(0x8012b0, 0);
    timing_pair(0x8012b2, 16);
    timing_pair(0x8012b4, 16);
    timing_pair(0x8012b6, 50);
    timing_pair(0x8012b8, 88);
    timing_pair(0x8012ba, 88);
}

FN(configure_timing_a4)
void configure_timing_a4(void)
{
    REG8(0x801284) = (REG8(0x801284) & 0xf8) | 2;
    timing_pair(0x8012a4, 0);
    timing_pair(0x8012a6, 16);
    timing_pair(0x8012a8, 98);
    timing_pair(0x8012aa, 100);
    timing_pair(0x8012ac, 106);
    timing_pair(0x8012ae, 106);
    timing_pair(0x8012bc, 98);
}

extern u8 band_mode, scan_data[16], channels[12];

FN(rotate_channel)
void rotate_channel(u8 old)
{
    int i;
    for (i = 0; i < SCAN_COUNT; i++)
        if (scan_data[i] == old)
            break;
    if (i >= SCAN_COUNT)
        return;
    /* The empty constraint emits no instruction. Keep the index in a register across the
       two loops so GCC 4.5 does not move the shift-address calculation into the search. */
    __asm__("" : "+r"(i));
    for (; i < SCAN_COUNT - 1; i++)
        scan_data[i] = scan_data[i + 1];
    scan_data[SCAN_COUNT - 1] = old;
    if (scan_data[0]) {
        for (i = 0; i < CHANNEL_COUNT; i++) {
            if (channels[i] == old) {
                channels[i] = scan_data[0];
                break;
            }
        }
    }
}

FN(advance_handshake)
void advance_handshake(void)
{
    u8 mode = band_mode;
    if (handshake != 2)
        return;
    if (mode == 3)
        return;
    if (mode == 0)
        return;
    if (mode == 6)
        return;
    if (mode < CHANNEL_COUNT) {
        rotate_channel(channels[mode]);
        handshake = 3;
    }
}

extern u8 ef_pending, pending20, pending7, ee_flags, ee_pending;

FN(clear_pending)
void clear_pending(void)
{
    ef_pending = 0;
    pending20 = 0;
    pending7 = 0;
    ee_flags = 0;
    ee_pending = 0;
}

extern u8 active_kind;
extern u32 have_reply;
extern int accept_link(u8 *);
extern void receive_payload(u8 *);

FN(parse_response)
void parse_response(void)
{
    u8 *p = receive_buffer;
    if (!(p[(u16)(REG8(p) + 3)] & 1) && p[0] == (p[4] & 63) + 11) {
        if (p[5] == 1) {
            if (accept_link(p))
                have_reply = 1;
        } else if (p[5] == 2 && active_kind == 2) {
            receive_payload(p);
            have_reply = 1;
        }
    }
    p[0] = 1;
}

extern void rf_emi_stop(void), sleep_us(u32);
extern u8 config[];

FN(set_test_mode)
u8 set_test_mode(u8 command, u8 a, u8 b)
{
    switch (command) {
        case 0:
            rf_emi_stop();
            sleep_us(50000);
            emi_state[0] = 0;
            emi_state[1] = 0;
            emi_state[2] = 0;
            config[CFG_MODE] = MODE_USB;
            break;
        case 1:
            if (emi_state[0] == 0) {
                emi_state[0] = 1;
                emi_state[1] = b;
                emi_state[2] = a;
                config[CFG_MODE] = MODE_EMI;
            } else if (emi_state[0] == 2) {
                emi_state[0] = 3;
                emi_state[1] = b;
                emi_state[2] = a;
            }
            break;
        case 2:
            rf_emi_stop();
            sleep_us(50000);
            emi_state[0] = 0;
            break;
    }
    return 1;
}

#include "packet.h"

extern u8 link_state, pair_flag, peer_changed;
extern u32 response_count, accepted_count;

FN(accept_link)
int accept_link(u8 *buf)
{
    const PairFields *p = (const PairFields *)buf;
    if (link_state == LINK_PAIRING) {
        if (p->kind == 1 && p->token == pairing.fields.token) {
            pair_flag = 1;
            if (unit_id.raw != p->peer.raw)
                peer_changed = 1;
            else
                peer_changed = 0;
            unit_id.raw = p->peer.raw;
            return 1;
        }
    } else if (link_state == LINK_PAIRED && active_kind == 2) {
        ++response_count;
        if (p->kind == 2) {
            ++accepted_count;
            return 1;
        }
    }
    return 0;
}

extern u8 enabled;

FN(init_input_state)
void init_input_state(void)
{
    InputState *s = &input_state;
    if (enabled == 1)
        s->mode = 3;
    else if (!enabled)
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
