#include "driver/irq.h"
#include <misc.h>

void irq_init(void)
{
    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_3);
}

void irq_enable(IRQn_Type irq, IrqPriority priority)
{
    NVIC_InitTypeDef config;
    config.NVIC_IRQChannel = irq;
    config.NVIC_IRQChannelPreemptionPriority = priority;
    config.NVIC_IRQChannelSubPriority = 0;
    config.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&config);
}
