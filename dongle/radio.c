/* Receiver radio setup, listening and pairing. */
#include <string.h>
#include "driver.h"
#include "radio.h"
#include "receiver.h"
#include "test_mode.h"

u8 slots[RX_SLOT_COUNT][RX_SLOT_BYTES];
u8 reserved_after_slots[36];
u32 last_id;

_attribute_ram_code_sec_ void listen(void)
{
    int changed = last_channel != channel_index;
    if (changed)
        reg_gpio_pd_out ^= BIT(3);
    phase = TX_WAIT_REPLY;
    if (changed)
        reg_gpio_pb_out |= BIT(2);
    rf_set_tx_rx_off();
    power_change();
    radio_power();
    tune(channel_index, 0x8000);
    reg_rf_ll_ctrl_0 = 0x45;
    REG_ADDR8(0x428) = 0x81;
    reg_rf_ll_ctrl_0 = 0x65;
    if (changed)
        reg_gpio_pb_out &= ~BIT(2);
    last_channel = channel_index;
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
    reg_rf_ll_ctrl_2 &= ~7;
    irq_disable();
    CLEAR_ALL_RFIRQ_STATUS;
    reg_irq_mask |= FLD_IRQ_ZB_RT_EN;
    reg_rf_irq_mask &= ~FLD_RF_IRQ_ALL;
    reg_rf_irq_mask |= FLD_RF_IRQ_TX | FLD_RF_IRQ_RX;
    timer0_set_mode(TIMER_MODE_SYSCLK, 0, TIMER_COUNTS_PER_MS);
    timer_start(TIMER0);
    emi.state = TONE_IDLE;
    emi.channel = 0;
    emi.power = 0;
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
