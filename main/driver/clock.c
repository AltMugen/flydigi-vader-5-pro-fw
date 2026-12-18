#include "mh2113.h"

#define USB_DIV_MASK 0x80c00000u
#define ADC_DIV_MASK 0x6000c000u
#define PLL_HIGH_BIT (1u << 28)

static const volatile uint8_t bus_shift[16] = {
    0, 0, 0, 0, 1, 2, 3, 4, 1, 2, 3, 4, 6, 7, 8, 9
};
static const volatile uint8_t adc_divisor[16] = {
    2, 4, 6, 8, 16, 32, 36, 48, 64, 72, 96, 120, 144, 168, 192, 216
};

void usb_clock_config(uint32_t divider)
{
    RCC->CFGR &= ~USB_DIV_MASK;
    RCC->CFGR |= divider;
}

void adc_clock_config(uint32_t divider)
{
    RCC->CFGR = (RCC->CFGR & ~ADC_DIV_MASK) | divider;
}

void clock_frequencies(RCC_ClocksTypeDef *clocks)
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
