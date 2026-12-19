#include "mh2113.h"
#include "startup/ram_calls.h"
#include <stm32f10x_flash.h>

#define PLL_MUL18 0x10040000u

RAM_CODE void configure_clocks(void)
{
    RCC_DeInit();
    RCC_HSEConfig(RCC_HSE_ON);
    while (!RCC_GetFlagStatus(RCC_FLAG_HSERDY)) {
    }
    RCC_PLLCmd(DISABLE);
    FLASH_SetLatency(FLASH_Latency_2);
    FLASH->ACR |= FLASH_ACR_PRFTBE;
    MH_RCC_PLLConfig(RCC_PLLSource_HSE_Div1, PLL_MUL18, 1);
    RCC_PLLCmd(ENABLE);
    while (!RCC_GetFlagStatus(RCC_FLAG_PLLRDY)) {
    }
    RCC_SYSCLKConfig(RCC_SYSCLKSource_PLLCLK);
    RCC_HCLKConfig(RCC_SYSCLK_Div1);
    RCC_PCLK1Config(RCC_HCLK_Div2);
    RCC_PCLK2Config(RCC_HCLK_Div1);
    RCC_LSICmd(ENABLE);
    while (!RCC_GetFlagStatus(RCC_FLAG_LSIRDY)) {
    }
    RCC_HSICmd(ENABLE);
    while (!RCC_GetFlagStatus(RCC_FLAG_HSIRDY)) {
    }
}
