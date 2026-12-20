#include "driver/reset.h"
#include <misc.h>
#include <stm32f10x_pwr.h>
#include <stm32f10x_rcc.h>

ResetReason reset_reason(void)
{
    if (PWR_GetFlagStatus(PWR_FLAG_WU) == SET) {
        PWR_ClearFlag(PWR_FLAG_WU);
        return RESET_WAKE;
    }
    if (RCC_GetFlagStatus(RCC_FLAG_PINRST) == SET) {
        RCC_ClearFlag();
        return RESET_PIN;
    }
    if (RCC_GetFlagStatus(RCC_FLAG_PORRST) == SET) {
        RCC_ClearFlag();
        return RESET_POWER;
    }
    if (RCC_GetFlagStatus(RCC_FLAG_SFTRST) == SET) {
        RCC_ClearFlag();
        return RESET_SOFTWARE;
    }
    if (RCC_GetFlagStatus(RCC_FLAG_IWDGRST) == SET) {
        RCC_ClearFlag();
        return RESET_IWDG;
    }
    if (RCC_GetFlagStatus(RCC_FLAG_WWDGRST) == SET) {
        RCC_ClearFlag();
        return RESET_WWDG;
    }
    return RESET_UNKNOWN;
}

void board_reset(void)
{
    __DSB();
    NVIC_SystemReset();
}
