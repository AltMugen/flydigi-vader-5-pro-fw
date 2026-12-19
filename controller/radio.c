/* Controller radio setup, transmission and interrupts. */
#include "driver.h"
#include "app.h"
#include "tx.h"
#include "radio.h"

volatile u16 rx_window_timeouts;
int power_ctrl_state;
volatile u32 tx_power_timer;
enum { PREAMBLE_LENGTH = 4, SYNC_THRESHOLD = 38 };
volatile u32 rx_window = UNPAIRED_RX_WAIT_US;
RxBuffer receive_buffer _attribute_aligned_(4);

_attribute_ram_code_sec_ void radio_init(void)
{
    rf_mode_init();
    rf_set_pri_2M_mode();
    init_settle_times();
    init_radio_power();
    reg_dma_chn_en |= FLD_DMA_CHN_RF_RX | FLD_DMA_CHN_RF_TX;
    rf_rx_buffer_set((u8 *)&receive_buffer, sizeof receive_buffer, 0);
    reg_rf_acc_len = (reg_rf_acc_len & ~FLD_RF_ACC_LEN) | 5;
    RF_SYNC_THRESHOLD = SYNC_THRESHOLD;
    RF_PREAMBLE = PREAMBLE_CONFIG(PREAMBLE_LENGTH);
    rf_set_tx_rx_off();
    irq_disable();
    reg_irq_src = ~0u;
    CLEAR_ALL_RFIRQ_STATUS;
    reg_irq_mask |= FLD_IRQ_ZB_RT_EN;
    reg_rf_irq_mask &= ~FLD_RF_IRQ_ALL;
    reg_rf_irq_mask |=
        FLD_RF_IRQ_RX | FLD_RF_IRQ_TX | FLD_RF_IRQ_RX_TIMEOUT | FLD_RF_IRQ_FIRST_TIMEOUT;
    irq_enable();
}

static _attribute_ram_code_sec_ void start_rx(u32 now, u32 wait)
{
    rf_set_tx_rx_off_auto_mode();
    RF_RX_WAIT_US = wait - 1;
    RF_START_TICK = now;
    reg_rf_ll_ctrl_3 |= FLD_RF_CMD_SCHEDULE_EN;
    RF_LL_COMMAND_WIDE = RF_SINGLE_RX;
}

_attribute_ram_code_sec_ void radio_irq(void)
{
    u16 status = reg_rf_irq_status;
    if (!status)
        return;
    if (status & FLD_RF_IRQ_TX) {
        transmit_state = TX_WAIT_REPLY;
        reg_rf_irq_status = FLD_RF_IRQ_TX;
        u32 now = clock_time();
        start_rx(now, rx_window);
    }
    if (status & FLD_RF_IRQ_RX) {
        transmit_state = TX_RECEIVED;
        reg_rf_irq_status = FLD_RF_IRQ_RX;
    }
    if (status & FLD_RF_IRQ_FIRST_TIMEOUT) {
        ++rx_window_timeouts;
        transmit_state = TX_TIMEOUT;
        reg_rf_irq_status = FLD_RF_IRQ_FIRST_TIMEOUT;
    }
}

_attribute_ram_code_sec_ void send_frame(const void *src)
{
    radio_power();
    rf_set_channel((s8)hop_channels[rf_hop_position], 0);
    RF_START_TICK = clock_time();
    reg_rf_ll_ctrl_3 |= FLD_RF_CMD_SCHEDULE_EN;
    RF_LL_COMMAND = RF_SINGLE_TX;
    reg_dma3_addr = (u16)(u32)src;
}
