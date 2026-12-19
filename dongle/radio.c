/* Receiver radio setup and DMA interrupts. */
#include "driver.h"
#include "radio_timing.h"
#include "radio.h"
#include "pairing.h"
#include "parse.h"
#include "channels.h"
#include "link.h"
#include "test_mode.h"

enum { PREAMBLE_LENGTH = 2, SYNC_THRESHOLD = 35, MAX_POWER_INDEX = 63 };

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
    reg_rf_acc_len = (reg_rf_acc_len & ~FLD_RF_ACC_LEN) | ACCESS_CODE_BYTES;
    RF_SYNC_THRESHOLD = SYNC_THRESHOLD;
    rf_set_power_level_index(MAX_POWER_INDEX);
    use_access_code(pairing_access_code, PAIR_ACCESS_TAG);
    init_settle_times();
    RF_PREAMBLE = PREAMBLE_CONFIG(PREAMBLE_LENGTH);
    init_radio_power();
    rf_set_tx_rx_off();
    RF_RX_PIPES = (RF_RX_PIPES & ~RX_PIPE_MASK) | BIT(0);
    RF_TX_PIPE = RF_TX_PIPE & ~TX_PIPE_MASK;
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
    phase = TX_WAIT_REPLY;
    rf_set_tx_rx_off();
    power_change();
    radio_power();
    tune(channel_index);
    rf_set_rxmode();
}

_attribute_ram_code_sec_ void start_response(int length)
{
    phase = TX_SENDING;
    response.dma_length = length + 1;
    response.length = length;
    RF_TX_PIPE = TX_PIPE_FORCE;
    rf_set_tx_rx_off();
    rf_start_stx(&response, clock_time());
}

_attribute_ram_code_sec_ void rx_done(void)
{
    phase = TX_RECEIVED;
    /* Hand the other DMA slot to the radio before parsing this frame. */
    frame = &slots[rx_slot_index];
    rx_slot_index = (rx_slot_index + 1) & (RX_SLOT_COUNT - 1);
    rf_rx_buffer_set(slots[rx_slot_index].dma, sizeof slots[0], 0);
    RxSlot *rx = frame;
    if (RF_TPLL_PACKET_CRC_OK(rx->dma) && RF_TPLL_PACKET_LENGTH_OK(rx->dma)) {
        int accepted = pairing && (rx->packet.kind & RF_KIND_MASK) == RF_KIND_PAIR
                           ? accept_pair(rx)
                           : parse_frame(rx);
        if (accepted)
            idle_time_ms = 0;
    }
    rx->dma[0] = 1;
}

_attribute_ram_code_sec_ void tx_done(void)
{
    if (!pairing)
        link_established = 1;
    listen();
}
