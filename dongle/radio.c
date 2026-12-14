/* Receiver radio setup, listening and pairing. */
#include <string.h>
#include "driver.h"
#include "radio.h"
#include "receiver.h"
#include "test_mode.h"

int power_ctrl_state = 0;

RxSlot slots[RX_SLOT_COUNT];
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
    rf_set_rxmode();
    if (changed)
        reg_gpio_pb_out &= ~BIT(2);
    last_channel = channel_index;
}

void setup_radio(void)
{
    rf_mode_init();
    rf_set_pri_2M_mode();
    rf_rx_buffer_set(slots[0].dma, sizeof slots[0], 0);
    reg_rf_acc_len = (reg_rf_acc_len & ~FLD_RF_ACC_LEN) | 5;
    REG_ADDR8(0x420) = 35;
    rf_set_power_level_index(63);
    use_access_code(pairing_access_code, PAIR_ACCESS_TAG);
    init_settle_times();
    REG_ADDR8(0x402) = 0x42;
    init_radio_power();
    rf_set_tx_rx_off();
    rf_rx_acc_code_enable(BIT(0));
    rf_tx_acc_code_select(0);
    irq_disable();
    CLEAR_ALL_RFIRQ_STATUS;
    reg_irq_mask |= FLD_IRQ_ZB_RT_EN;
    reg_rf_irq_mask &= ~FLD_RF_IRQ_ALL;
    reg_rf_irq_mask |= FLD_RF_IRQ_TX | FLD_RF_IRQ_RX;
    timer0_set_mode(TIMER_MODE_SYSCLK, 0, TIMER_COUNTS_PER_MS);
    timer_start(TIMER0);
    reset_tone();
}

static inline int finish_pairing(void)
{
    pair_callback = check_id;
    return 1;
}

int accept_pair(const RxSlot *rx)
{
    u8 level = RF_NRF_ESB_PACKET_RSSI_GET(rx->dma);
    if (!smoothed_rssi)
        smoothed_rssi = level;
    int delta = recent_pair_rssi - level;
    if ((delta < 0 ? -delta : delta) <= 16)
        smoothed_rssi = (smoothed_rssi * 2 + level) / 3;
    recent_pair_rssi = level;
    if (smoothed_rssi > (unsigned)(46 - settings.rssi_threshold)) {
        const PairPacket *request = &rx->pairing;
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
            u32 id = receiver_id;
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
