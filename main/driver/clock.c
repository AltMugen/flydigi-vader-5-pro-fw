/* MH2113 clock tree. The SPL interface is shared with the other drivers,
 * but the PLL multiplier and the USB and ADC dividers have extra bits. */
#include "mh2113.h"

#define USB_DIV_MASK 0x80c00000u
#define ADC_DIV_MASK 0x6000c000u
#define PLL_HIGH_BIT (1u << 28)

static const volatile uint8_t bus_shift[16] = {0, 0, 0, 0, 1, 2, 3, 4, 1, 2, 3, 4, 6, 7, 8, 9};
static const volatile uint8_t adc_divisor[16] = {2,  4,  6,  8,   16,  32,  36,  48,
                                                 64, 72, 96, 120, 144, 168, 192, 216};

/* Use the Cortex-M3 bit-band alias for atomic oscillator enables. */
static void set_clock_bit(volatile uint32_t *reg, unsigned bit, FunctionalState state)
{
    uintptr_t offset = (uintptr_t)reg - PERIPH_BASE;
    volatile uint32_t *alias = (volatile uint32_t *)(PERIPH_BB_BASE + 32 * offset);
    alias[bit] = state;
}

void RCC_DeInit(void)
{
    /* The power-on reset sequence clears the original divider fields.
     * The extended MH2113 fields are programmed separately below. */
    RCC->CR |= RCC_CR_HSION;
    RCC->CFGR &= ~(RCC_CFGR_SW | RCC_CFGR_SWS | RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2 |
                   RCC_CFGR_ADCPRE | RCC_CFGR_MCO);
    RCC->CR &= ~(RCC_CR_PLLON | RCC_CR_CSSON | RCC_CR_HSEON);
    RCC->CR &= ~RCC_CR_HSEBYP;
    RCC->CFGR &= ~(RCC_CFGR_PLLSRC | RCC_CFGR_PLLXTPRE | RCC_CFGR_PLLMULL | RCC_CFGR_USBPRE);
    RCC->CIR = RCC_CIR_LSIRDYC | RCC_CIR_LSERDYC | RCC_CIR_HSIRDYC | RCC_CIR_HSERDYC |
               RCC_CIR_PLLRDYC | RCC_CIR_CSSC;
}

void RCC_HSEConfig(uint32_t mode)
{
    RCC->CR &= ~RCC_CR_HSEON;
    RCC->CR &= ~RCC_CR_HSEBYP;
    switch (mode) {
        case RCC_HSE_ON:
            RCC->CR |= RCC_CR_HSEON;
            break;
        case RCC_HSE_Bypass:
            RCC->CR |= RCC_CR_HSEON | RCC_CR_HSEBYP;
            break;
    }
}

void RCC_HSICmd(FunctionalState state)
{
    set_clock_bit(&RCC->CR, 0, state);
}

void RCC_PLLCmd(FunctionalState state)
{
    set_clock_bit(&RCC->CR, 24, state);
}

void RCC_SYSCLKConfig(uint32_t source)
{
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | source;
}

void RCC_HCLKConfig(uint32_t divider)
{
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_HPRE) | divider;
}

void RCC_PCLK1Config(uint32_t divider)
{
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_PPRE1) | divider;
}

void RCC_PCLK2Config(uint32_t divider)
{
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_PPRE2) | (divider << 3);
}

void RCC_USBCLKConfig(uint32_t divider)
{
    RCC->CFGR &= ~USB_DIV_MASK;
    RCC->CFGR |= divider;
}

void RCC_ADCCLKConfig(uint32_t divider)
{
    RCC->CFGR = (RCC->CFGR & ~ADC_DIV_MASK) | divider;
}

void RCC_LSICmd(FunctionalState state)
{
    set_clock_bit(&RCC->CSR, 0, state);
}

void RCC_GetClocksFreq(RCC_ClocksTypeDef *clocks)
{
    uint32_t sys = HSI_VALUE;
    if ((RCC->CFGR & RCC_CFGR_SWS) == RCC_CFGR_SWS_PLL) {
        uint32_t bits = RCC->CFGR & RCC_CFGR_PLLMULL;
        uint32_t external = RCC->CFGR & RCC_CFGR_PLLSRC;
        uint32_t mul;
        if (RCC->CFGR & PLL_HIGH_BIT)
            mul = ((bits >> 18) | 16) + 1;
        else
            mul = (bits >> 18) + 2;
        if (!external)
            sys = (HSI_VALUE / 2) * mul;
        else if (RCC->CFGR & RCC_CFGR_PLLXTPRE)
            sys = (HSE_VALUE / 2) * mul;
        else
            sys = HSE_VALUE * mul;
    }
    clocks->SYSCLK_Frequency = sys;
    uint32_t hclk = sys >> bus_shift[(RCC->CFGR >> 4) & 15];
    clocks->HCLK_Frequency = hclk;
    clocks->PCLK1_Frequency = hclk >> bus_shift[(RCC->CFGR >> 8) & 7];
    clocks->PCLK2_Frequency = hclk >> bus_shift[(RCC->CFGR >> 11) & 7];

    /* MH2113 splits the ADC divider index across bits 30:29 and 15:14. */
    uint32_t prescaler = RCC->CFGR & ADC_DIV_MASK;
    uint32_t index = (prescaler >> 27) | ((prescaler >> 14) & 3);
    clocks->ADCCLK_Frequency = clocks->PCLK2_Frequency / adc_divisor[index];
}

void RCC_AHBPeriphClockCmd(uint32_t mask, FunctionalState state)
{
    if (state != DISABLE)
        RCC->AHBENR |= mask;
    else
        RCC->AHBENR &= ~mask;
}

void RCC_APB2PeriphClockCmd(uint32_t mask, FunctionalState state)
{
    if (state != DISABLE)
        RCC->APB2ENR |= mask;
    else
        RCC->APB2ENR &= ~mask;
}

void RCC_APB1PeriphClockCmd(uint32_t mask, FunctionalState state)
{
    if (state != DISABLE)
        RCC->APB1ENR |= mask;
    else
        RCC->APB1ENR &= ~mask;
}

void RCC_APB2PeriphResetCmd(uint32_t mask, FunctionalState state)
{
    if (state != DISABLE)
        RCC->APB2RSTR |= mask;
    else
        RCC->APB2RSTR &= ~mask;
}

FlagStatus RCC_GetFlagStatus(uint8_t flag)
{
    uint32_t value;
    unsigned group = flag >> 5;
    if (group == 1)
        value = RCC->CR;
    else if (group == 2)
        value = RCC->BDCR;
    else
        value = RCC->CSR;
    return (value >> (flag & 31)) & 1;
}

void RCC_ClearFlag(void)
{
    RCC->CSR |= RCC_CSR_RMVF;
}
