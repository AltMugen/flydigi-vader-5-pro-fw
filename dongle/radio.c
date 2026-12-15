/* Receiver radio setup and DMA interrupts. */
#include "driver.h"
#include "radio.h"
#include "receiver.h"
#include "test_mode.h"
#include "radio_frame.h"

int power_ctrl_state;
volatile u32 tx_power_timer;
static volatile u8 last_channel;
TxPhase phase = TX_WAIT_REPLY;

/* Each RX slot and the shared TX response are addressed directly by DMA. */
RxSlot slots[RX_SLOT_COUNT] _attribute_aligned_(4);
Response response _attribute_aligned_(4);
RxSlot *volatile frame;
static u32 rx_slot_index;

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
    tune(channel_index);
    rf_set_rxmode();
    if (changed)
        reg_gpio_pb_out &= ~BIT(2);
    last_channel = channel_index;
}

_attribute_ram_code_sec_ void start_response(int length)
{
    phase = TX_SENDING;
    reg_gpio_pd_out |= BIT(2);
    response.dma_length = length + 1;
    response.length = length;
    rf_set_tx_pipe(0);
    rf_set_tx_rx_off();
    rf_start_stx(&response, clock_time());
}

_attribute_ram_code_sec_ int verify_frame(const u8 *data)
{
    return frame_checksum_error(data);
}

_attribute_ram_code_sec_ void rx_done(void)
{
    phase = TX_RECEIVED;
    ++rx_frame_irqs;
    reg_gpio_pa_out |= BIT(4);
    /* Hand the other DMA slot to the radio before parsing this frame. */
    frame = &slots[rx_slot_index];
    rx_slot_index = (rx_slot_index + 1) & (RX_SLOT_COUNT - 1);
    rf_rx_buffer_set(slots[rx_slot_index].dma, sizeof slots[0], 0);
    RxSlot *rx = frame;
    if (RF_NRF_ESB_PACKET_CRC_OK(rx->dma) && RF_NRF_ESB_PACKET_LENGTH_OK(rx->dma)) {
        int accepted = pairing && (rx->packet.kind & RF_KIND_MASK) == RF_KIND_PAIR
                           ? accept_pair(rx)
                           : parse_frame(rx);
        if (accepted)
            idle_time_ms = 0;
        /* Reload the shared pointer after dispatch, as in the stock ISR. */
        rx = frame;
    } else
        ++rx_bad_checksums;
    rx->dma[0] = 1;
    reg_gpio_pa_out &= ~BIT(4);
}

_attribute_ram_code_sec_ void tx_done(void)
{
    reg_gpio_pd_out &= ~BIT(2);
    if (!pairing) {
        link_established = 1;
        ++link_events;
    }
    ++tx_count;
    if (!hold_ticks)
        ++active_tx_total;
    listen();
}
