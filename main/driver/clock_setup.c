/* The two steps that bring the clocks up. SystemInit runs from the reset
 * handler and takes the 8 MHz crystal to 72 MHz the standard way.
 * configure_clocks runs later from SRAM and switches to 144 MHz. */
#include "driver/clock_setup.h"
#include "driver/mh2113_unlock.h"
#include "base/ram_code.h"
#include <stm32f10x_flash.h>
#include <stm32f10x_rcc.h>

/* How many times the ready flag of the crystal oscillator is polled. */
#define HSE_START_ATTEMPTS 0xf00
/* Multiplier 18 needs the extra high bit of the MH2113. */
#define PLL_MUL18 0x10040000u

static void start_pll(void)
{
    volatile uint32_t attempts = 0;
    volatile uint32_t ready = 0;

    RCC->CR |= RCC_CR_HSEON;
    do {
        ready = RCC->CR & RCC_CR_HSERDY;
        attempts++;
    } while (!ready && attempts != HSE_START_ATTEMPTS);
    /* Without the crystal the controller stays on the internal oscillator. */
    if (!(RCC->CR & RCC_CR_HSERDY))
        return;

    FLASH->ACR |= FLASH_ACR_PRFTBE;
    FLASH->ACR &= ~FLASH_ACR_LATENCY;
    FLASH->ACR |= FLASH_ACR_LATENCY_2;
    RCC->CFGR |= RCC_CFGR_HPRE_DIV1;
    RCC->CFGR |= RCC_CFGR_PPRE2_DIV1;
    RCC->CFGR |= RCC_CFGR_PPRE1_DIV2;
    RCC->CFGR &= ~(RCC_CFGR_PLLSRC | RCC_CFGR_PLLXTPRE | RCC_CFGR_PLLMULL);
    RCC->CFGR |= RCC_CFGR_PLLSRC_HSE | RCC_CFGR_PLLMULL9;
    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY)) {
    }

    RCC->CFGR &= ~RCC_CFGR_SW;
    RCC->CFGR |= RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {
    }
}

void SystemInit(void)
{
    RCC->CR |= RCC_CR_HSION;
    RCC->CFGR &= 0xf8ff0000u;
    RCC->CR &= ~(RCC_CR_HSEON | RCC_CR_CSSON | RCC_CR_PLLON);
    RCC->CR &= ~RCC_CR_HSEBYP;
    RCC->CFGR &= 0xff80ffffu;
    RCC->CIR = 0x009f0000u;
    start_pll();
    SCB->VTOR = FLASH_BASE + 0x5000;
}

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
