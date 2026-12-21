#include "driver/delay.h"
#include "base/clock.h"
#include <misc.h>

/* SysTick counts in a millisecond, set by delay_init. */
static uint32_t per_ms;

/* Run SysTick once from count down to zero and wait for it. The counter is
 * left enabled; delay_ms stops it. */
static void spin_ticks(uint32_t count)
{
    SysTick->LOAD = count;
    SysTick->VAL = 0;
    SysTick->CTRL |= SysTick_CTRL_ENABLE_Msk;
    uint32_t ctrl;
    do {
        ctrl = SysTick->CTRL;
    } while ((ctrl & SysTick_CTRL_ENABLE_Msk) && !(ctrl & SysTick_CTRL_COUNTFLAG_Msk));
}

void delay_ms(uint32_t ms)
{
    /* The reload register holds 24 bits, so a long delay takes several runs. */
    uint32_t remaining = ms * per_ms;
    while (remaining > SysTick_LOAD_RELOAD_Msk) {
        spin_ticks(SysTick_LOAD_RELOAD_Msk);
        remaining -= SysTick_LOAD_RELOAD_Msk;
    }
    if (remaining)
        spin_ticks(remaining);
    SysTick->CTRL &= ~SysTick_CTRL_ENABLE_Msk;
    SysTick->VAL = 0;
}

void delay_init(void)
{
    SysTick_CLKSourceConfig(SysTick_CLKSource_HCLK_Div8);
    per_ms = 17380; /* Factory delay count at 144 MHz. */
}
