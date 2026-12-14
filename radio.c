/* Radio timing, channel scan and link setup. */
#include <string.h>
#include "driver.h"
#include "app.h"
#include "b80_registers.h"

u8 reserved_after_session_tick[44];
u8 receive_buffer[64];
u8 reserved_after_receive_buffer[48];
TxSettings tx_settings;
u16 stat_3954[4];

#define DEFAULT_HOPS {5, 28, 56, 40, 8, 32, 75, 12, 36, 68}
#define DEFAULT_SCAN {28, 56, 8, 32, 64, 12, 36, 68, 16, 44, 72, 20, 48, 24, 52}

static const u8 hopping[CHANNEL_COUNT] = DEFAULT_HOPS;
static const u8 scan[SCAN_COUNT] = DEFAULT_SCAN;
static u8 scan_order[SCAN_COUNT] = DEFAULT_SCAN;
u8 hop_channels[CHANNEL_COUNT] = DEFAULT_HOPS;

Queue usb_tx_queue = QUEUE_INIT(usb_tx_storage);
volatile u32 rx_window = 350;
u8 *link_settings = (u8 *)defaults + 17;
u8 band_mode = 0xff;

static inline void timing_pair(u32 addr, u8 value)
{
    REG8(addr) = value;
    REG8(addr + 1) &= ~1;
}

_attribute_ram_code_sec_ void start_rx(u32 now, u32 wait)
{
    REG8(0x800f00) = 0x80;
    RF_WAIT_TICKS = wait - 1;
    RF_START_TICK = now;
    RF_LL_CTRL3 |= 4;
    REG16(0x800f00) = 0x3f86;
}

_attribute_ram_code_sec_ void power_tick(void)
{
    u32 previous = last_tick;
    if (SYSTEM_TICK - previous > TICKS_MS(2000)) {
        last_tick = SYSTEM_TICK;
        power_state = 1;
    }
}

_attribute_ram_code_sec_ void power_change(void)
{
    if (power_state == 1)
        power_state = 0;
    else
        power_state = 2;
}

_attribute_ram_code_sec_ void radio_power(void)
{
    if (power_state > 1) {
        REG8(0x800f04) = 70;
        REG8(0x801229) |= 2;
        REG8(0x800f0c) = 54;
        REG8(0x801229) |= 1;
    } else {
        REG8(0x800f04) = 112;
        REG8(0x801229) &= ~2;
        REG8(0x800f0c) = 84;
        REG8(0x801229) &= ~1;
    }
}

_attribute_ram_code_sec_ void frame_sum(u8 *frame)
{
    short end = frame[4] - 1;
    u8 i = 0;
    u8 sum = 0;
    for (; i < end; i++)
        sum += frame[5 + i];
    frame[5 + end] = sum;
}

_attribute_ram_code_sec_ u8 next_channel(u8 unused, u8 channel)
{
    (void)unused;
    return (channel + 1) % CHANNEL_COUNT;
}

_attribute_ram_code_sec_ int verify_frame(u8 *frame)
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

_attribute_ram_code_sec_ void radio_init(void)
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
    irq_disable();
    IRQ_SOURCE = ~0u;
    RF_IRQ_STATUS = 0xffff;
    IRQ_MASK |= 0x2000;
    RF_IRQ_MASK &= 0xc000;
    RF_IRQ_MASK |= 0x407;
    irq_enable();
}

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

void setup_usb(void)
{
    init_usb_fifo();
    store_callback(usb_callback);
    USB_EP_ENABLE = 0x7e;
    reset_usb_queue();
    gpio_set_func(4, 0);
    gpio_set_func(2, 0);
    gpio_set_input_en(6, 1);
    analog_write(11, analog_read(11) | 128);
    init_input_state();
    clear_pending();
}

/* Split off the tail so TC32 can copy full words inline. */
static inline void copy_channels(u8 *dst, const u8 *src, unsigned n)
{
    unsigned bulk = n & ~3u;
    memcpy(dst, src, bulk);
    memcpy(dst + bulk, src + bulk, n - bulk);
}

void reset_channels(void)
{
    handshake = 0;
    band_mode = 0;
    countdown = 0;
    boost = 0;
    copy_channels(hop_channels, hopping, sizeof hopping);
    copy_channels(scan_order, scan, sizeof scan);
}

void drop_link(void)
{
    channel_idx = 0;
    link_up = 0;
    tick_window = 0;
    link_seen = 0;
    reset_channels();
}

void rotate_channel(u8 old)
{
    int i;
    for (i = 0; i < SCAN_COUNT; i++)
        if (scan_order[i] == old)
            break;
    if (i >= SCAN_COUNT)
        return;
    for (; i < SCAN_COUNT - 1; i++)
        scan_order[i] = scan_order[i + 1];
    scan_order[SCAN_COUNT - 1] = old;
    if (scan_order[0]) {
        for (i = 0; i < CHANNEL_COUNT; i++) {
            if (hop_channels[i] == old) {
                hop_channels[i] = scan_order[0];
                break;
            }
        }
    }
}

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
        rotate_channel(hop_channels[mode]);
        handshake = 3;
    }
}
