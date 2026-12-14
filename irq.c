/* Dispatch UART, timer and radio interrupts. */
#include "compiler.h"
#include "app.h"
#include "b80_registers.h"

_attribute_ram_code_sec_ void irq_handler(void)
{
    uart_irq();
    if (IRQ_SOURCE & 1) {
        if (app_config[CFG_MODE] == MODE_RADIO) {
            decay();
            tx_timer();
        } else if (!app_config[CFG_MODE])
            other_timer();
        TIMER_STATUS = 1;
    }
    if (app_config[CFG_MODE] == MODE_RADIO)
        radio_irq();
    IRQ_SOURCE = ~0u;
}
