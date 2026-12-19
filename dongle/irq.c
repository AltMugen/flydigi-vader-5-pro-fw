/* Dispatch timer and radio interrupts. */
#include "register.h"
#include "radio.h"
#include "status.h"

_attribute_ram_code_sec_ void irq_handler(void)
{
    if (reg_irq_src & FLD_IRQ_TMR0_EN) {
        timer_tick();
        reg_tmr_sta = FLD_TMR_STA_TMR0;
    }
    u16 status = reg_rf_irq_status;
    if (status) {
        if (status & FLD_RF_IRQ_TX) {
            tx_done();
            reg_rf_irq_status = FLD_RF_IRQ_TX;
        }
        if (status & FLD_RF_IRQ_RX) {
            rx_done();
            reg_rf_irq_status = FLD_RF_IRQ_RX;
        }
    }
    reg_irq_src = ~0u;
}
