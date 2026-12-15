/* Controller radio setup and frame checks. */
#include "driver.h"
#include "app.h"
#include "tx.h"
#include "radio.h"
#include "radio_frame.h"

volatile u16 rx_window_timeouts;
u16 rx_bad_checksums;
int power_ctrl_state;
volatile u32 tx_power_timer;
volatile u32 rx_window = 350;
RxBuffer receive_buffer _attribute_aligned_(4);

_attribute_ram_code_sec_ void frame_sum(u8 *data)
{
    const short end = data[RF_LENGTH_OFFSET] - 1;
    u8 sum = 0;
    for (u8 i = 0; i < end; ++i)
        sum += data[RF_KIND_OFFSET + i];
    data[RF_KIND_OFFSET + end] = sum;
}

_attribute_ram_code_sec_ int verify_frame(const u8 *data)
{
    return frame_checksum_error(data);
}

_attribute_ram_code_sec_ void radio_init(void)
{
    rf_mode_init();
    rf_set_pri_2M_mode();
    init_settle_times();
    init_radio_power();
    reg_dma_chn_en |= FLD_DMA_CHN_RF_RX | FLD_DMA_CHN_RF_TX;
    rf_rx_buffer_set((u8 *)&receive_buffer, sizeof receive_buffer, 0);
    reg_rf_acc_len = (reg_rf_acc_len & ~FLD_RF_ACC_LEN) | 5;
    REG_ADDR8(0x420) = 38;
    REG_ADDR8(0x402) = 0x44;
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
    write_reg8(0xf00, 0x80);
    RF_WAIT_TICKS = wait - 1;
    RF_START_TICK = now;
    reg_rf_ll_ctrl_3 |= FLD_RF_CMD_SCHEDULE_EN;
    REG_ADDR16(0xf00) = 0x3f86;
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
    REG_ADDR8(0xf00) = 0x85;
    reg_dma3_addr = (u16)(u32)src;
}
