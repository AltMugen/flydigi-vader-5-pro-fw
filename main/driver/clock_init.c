#include "mh2113.h"
#include <stm32f10x_flash.h>
#include "startup/ram_calls.h"

#define PLL_MUL18 0x10040000u

FLASH_CALL(RCC_DeInit);
FLASH_CALL(RCC_HSEConfig);
FLASH_CALL(RCC_GetFlagStatus);
FLASH_CALL(RCC_PLLCmd);
FLASH_CALL(FLASH_SetLatency);
FLASH_CALL(MH_RCC_PLLConfig);
FLASH_CALL(RCC_SYSCLKConfig);
FLASH_CALL(RCC_HCLKConfig);
FLASH_CALL(RCC_PCLK1Config);
FLASH_CALL(RCC_PCLK2Config);
FLASH_CALL(RCC_LSICmd);
FLASH_CALL(RCC_HSICmd);

void ram_clock_init(void)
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
