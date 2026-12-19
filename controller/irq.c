/* Dispatch UART, timer and radio interrupts. */
#include "register.h"
#include "link.h"
#include "radio.h"
#include "host.h"
#include "main_mcu.h"
#include "reports.h"
#include "settings.h"

_attribute_ram_code_sec_ void irq_handler(void)
{
    uart_irq();
    if (reg_irq_src & FLD_IRQ_TMR0_EN) {
        if (app_config.mode == MODE_RADIO) {
            decay();
            tx_timer();
        } else if (app_config.mode == MODE_USB)
            desktop_timer();
        reg_tmr_sta = FLD_TMR_STA_TMR0;
    }
    if (app_config.mode == MODE_RADIO)
        radio_irq();
    reg_irq_src = ~0u;
}
