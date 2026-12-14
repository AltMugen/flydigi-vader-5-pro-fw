/* Radio timing, channel scan and link setup. */
#include <string.h>
#include "driver.h"
#include "radio.h"
#include "receiver.h"

u8 slots[2][80];
u8 reserved_after_slots[36];
u32 last_id;

enum { TX_SETTLE_US = 113, RX_SETTLE_US = 85 };
#define DEFAULT_HOPS {5, 28, 56, 40, 8, 32, 75, 12, 36, 68}
#define DEFAULT_SCAN {28, 56, 8, 32, 64, 12, 36, 68, 16, 44, 72, 20, 48, 24, 52}

static const u8 hopping[CHANNEL_COUNT] = DEFAULT_HOPS;
static const u8 scan[SCAN_COUNT] = DEFAULT_SCAN;
static u8 scan_order[SCAN_COUNT] = DEFAULT_SCAN;

static void timing_pair(u32 addr, u8 value)
{
    REG_ADDR8(addr) = value;
    REG_ADDR8(addr + 1) &= ~1;
}

extern _attribute_ram_code_sec_ void power_tick(void);
extern _attribute_ram_code_sec_ void power_change(void);
_attribute_ram_code_sec_ void radio_power(void)
{
    if (power_ctrl_state > 1) {
        RF_TX_SETTLE_LO = 71 - 1;
        REG_ADDR8(0x1229) |= BIT(1);
        RF_RX_SETTLE_LO = 55 - 1;
        REG_ADDR8(0x1229) |= BIT(0);
    } else {
        RF_TX_SETTLE_LO = TX_SETTLE_US - 1;
        REG_ADDR8(0x1229) &= ~BIT(1);
        RF_RX_SETTLE_LO = RX_SETTLE_US - 1;
        REG_ADDR8(0x1229) &= ~BIT(0);
    }
}

_attribute_ram_code_sec_ void listen(void)
{
    int changed = last_channel != channel_index;
    if (changed)
        REG_ADDR8(0x51b) ^= BIT(3);
    phase = 3;
    if (changed)
        REG_ADDR8(0x50b) |= BIT(2);
    rf_set_tx_rx_off();
    power_change();
    radio_power();
    tune(channel_index, 0x8000);
    REG_ADDR8(0xf02) = 0x45;
    REG_ADDR8(0x428) = 0x81;
    REG_ADDR8(0xf02) = 0x65;
    if (changed)
        REG_ADDR8(0x50b) &= ~BIT(2);
    last_channel = channel_index;
}

void reset_channels(void)
{
    link_code = RF_SYNC;
    last_request = 0;
    memcpy(hop_channels, hopping, sizeof hopping);
    memcpy(scan_order, scan, sizeof scan);
}

void rotate_channel(u8 old)
{
    int i;
    for (i = 0; i < SCAN_COUNT; i++)
        if (scan_order[i] == old)
            break;
    if (i == SCAN_COUNT)
        return;
    for (; i < SCAN_COUNT - 1; i++)
        scan_order[i] = scan_order[i + 1];
    scan_order[SCAN_COUNT - 1] = old;
    if (!scan_order[0])
        return;
    for (i = 0; i < CHANNEL_COUNT; i++) {
        if (hop_channels[i] == old) {
            hop_channels[i] = scan_order[0];
            break;
        }
    }
}

void update_channel(u8 *data, u8 n)
{
    if (!connected || !data[n - 1])
        link_code = RF_SYNC;
    else if (data[n - 1] == HOP_SYNC_BYTE) {
        reset_channels();
        link_code = HOP_ACK;
    } else if (data[n - 1] != last_request) {
        last_request = data[n - 1];
        u8 old = data[n - 1] & 127;
        if (old <= 72) {
            rotate_channel(old);
            link_code = HOP_ACK;
        }
    }
}

void tune(s8 channel, u16 flags)
{
    (void)flags;
    rf_set_channel((s8)hop_channels[(u8)channel], 0);
}

void expire_pairing(void)
{
    if (!pair_start)
        pair_start = clock_time() | 1;
    else if (pairing && clock_time_exceed(pair_start, 100000)) {
        pairing = 0;
        pair_state = 0;
    }
}

void configure_timing_b0(void)
{
    REG_ADDR8(0x1284) = (REG_ADDR8(0x1284) & 0x87) | 0x30;
    timing_pair(0x12b0, 0);
    timing_pair(0x12b2, 16);
    timing_pair(0x12b4, 16);
    timing_pair(0x12b6, 50);
    timing_pair(0x12b8, 88);
    timing_pair(0x12ba, 88);
}

void configure_timing_a4(void)
{
    REG_ADDR8(0x1284) = (REG_ADDR8(0x1284) & 0xf8) | 2;
    timing_pair(0x12a4, 0);
    timing_pair(0x12a6, 16);
    timing_pair(0x12a8, 98);
    timing_pair(0x12aa, 100);
    timing_pair(0x12ac, 106);
    timing_pair(0x12ae, 106);
    timing_pair(0x12bc, 98);
}

void setup_radio(void)
{
    rf_mode_init();
    rf_set_pri_2M_mode();
    rf_rx_buffer_set(slots[0], sizeof slots[0], 0);
    reg_rf_acc_len = (reg_rf_acc_len & ~FLD_RF_ACC_LEN) | 5;
    REG_ADDR8(0x420) = 35;
    rf_set_power_level_index(63);
    use_access_code(pair_id, PAIR_ACCESS_TAG);
    REG_ADDR16(0xf06) = 0;
    RF_RX_SETTLE_LO = RX_SETTLE_US - 1;
    REG_ADDR16(0xf0e) = 0;
    RF_TX_SETTLE_LO = TX_SETTLE_US - 1;
    REG_ADDR8(0xf10) = 0;
    REG_ADDR8(0x402) = 0x42;
    power_ctrl_state = 0;
    tx_power_timer = clock_time() | 1;
    configure_timing_b0();
    REG_ADDR8(0x1229) &= ~BIT(0);
    configure_timing_a4();
    REG_ADDR8(0x1229) &= ~BIT(1);
    rf_set_tx_rx_off();
    REG_ADDR8(0x407) = (REG_ADDR8(0x407) & 0xc0) | 1;
    REG_ADDR8(0xf15) &= ~7;
    irq_disable();
    CLEAR_ALL_RFIRQ_STATUS;
    reg_irq_mask |= FLD_IRQ_ZB_RT_EN;
    reg_rf_irq_mask &= ~FLD_RF_IRQ_ALL;
    reg_rf_irq_mask |= FLD_RF_IRQ_TX | FLD_RF_IRQ_RX;
    timer0_set_mode(TIMER_MODE_SYSCLK, 0, 48000);
    timer_start(TIMER0);
    test_mode.phase = TONE_IDLE;
    test_mode.channel = 0;
    test_mode.power = 0;
}

static inline int finish_pairing(void)
{
    pair_callback = check_id;
    return 1;
}

int accept_pair(u8 *p)
{
    u8 level = p[p[0] + 2];
    if (!smooth_rssi)
        smooth_rssi = level;
    int delta = last_rssi - level;
    if ((delta < 0 ? -delta : delta) <= 16)
        smooth_rssi = (smooth_rssi * 2 + level) / 3;
    last_rssi = level;
    if (smooth_rssi > (unsigned)(46 - settings.threshold)) {
        const PairPacket *request = (const PairPacket *)p;
        if (peer && peer == request->controller_token) {
            ++confirmations;
        } else {
            if (!peer)
                peer = request->controller_token;
            confirmations = 0;
            pair_state = 0;
        }
        if (confirmations >= 2) {
            response.type = RF_KIND_PAIR;
            u32 id = access_id;
            for (int i = 0; i < 4; ++i)
                response.payload[i] = id >> (8 * i);
            for (int i = 0; i < 4; ++i)
                response.payload[i + 4] = peer >> (8 * i);
            response.length = PAIR_RADIO_LENGTH;
            response.dma_length = PAIR_DMA_LENGTH;
            if (!pair_state)
                return finish_pairing();
            start_response(PAIR_RADIO_LENGTH);
            return finish_pairing();
        }
    }
    return 0;
}
