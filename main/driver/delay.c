#include "delay.h"
#include <misc.h>

static volatile uint32_t tick_count;
uint32_t ticks_per_us;
uint32_t ticks_per_ms;

void delay_ms(uint32_t ms)
{
    uint32_t remaining = ms * ticks_per_ms;
    while (remaining > SysTick_LOAD_RELOAD_Msk) {
        SysTick->LOAD = SysTick_LOAD_RELOAD_Msk;
        SysTick->VAL = 0;
        SysTick->CTRL |= SysTick_CTRL_ENABLE_Msk;
        uint32_t ctrl;
        do {
            ctrl = SysTick->CTRL;
        } while ((ctrl & SysTick_CTRL_ENABLE_Msk) && !(ctrl & SysTick_CTRL_COUNTFLAG_Msk));
        remaining -= SysTick_LOAD_RELOAD_Msk;
    }
    if (remaining) {
        SysTick->LOAD = remaining;
        SysTick->VAL = 0;
        SysTick->CTRL |= SysTick_CTRL_ENABLE_Msk;
        uint32_t ctrl;
        do {
            ctrl = SysTick->CTRL;
        } while ((ctrl & SysTick_CTRL_ENABLE_Msk) && !(ctrl & SysTick_CTRL_COUNTFLAG_Msk));
    }
    SysTick->CTRL &= ~SysTick_CTRL_ENABLE_Msk;
    SysTick->VAL = 0;
}

void delay_init(void)
{
    SysTick_CLKSourceConfig(SysTick_CLKSource_HCLK_Div8);
    ticks_per_us = 144 / 8;
    ticks_per_ms = 17380; /* Factory delay count at 144 MHz. */
}

uint32_t ticks(void)
{
    return tick_count;
}

void tick_isr(void)
{
    ++tick_count;
}
