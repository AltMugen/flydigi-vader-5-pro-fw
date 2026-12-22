#include "driver/irq.h"
#include <misc.h>

void irq_init(void)
{
    /* Two bits of pre-emption priority, IRQ_SUB_BITS of sub-priority. */
    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);
}

void irq_enable(IRQn_Type irq, IrqPriority priority)
{
    NVIC_InitTypeDef config;
    config.NVIC_IRQChannel = irq;
    config.NVIC_IRQChannelPreemptionPriority = priority >> IRQ_SUB_BITS;
    config.NVIC_IRQChannelSubPriority = priority & ((1U << IRQ_SUB_BITS) - 1);
    config.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&config);
}

bool irq_hold(IRQn_Type irq)
{
    bool enabled = NVIC->ISER[(uint32_t)irq / 32] & 1U << (uint32_t)irq % 32;
    NVIC_DisableIRQ(irq);
    /* Without these the processor may still take it a few instructions on. */
    __DSB();
    __ISB();
    return enabled;
}

void irq_release(IRQn_Type irq, bool enabled)
{
    if (!enabled)
        return;
    NVIC_EnableIRQ(irq);
    __DSB();
    __ISB();
}
