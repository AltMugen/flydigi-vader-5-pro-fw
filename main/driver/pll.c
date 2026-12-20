#include "mh2113.h"

#define AUX_CLOCK (*(volatile uint32_t *)(RCC_BASE + 0xf0))
#define AUX_KEY   (*(volatile uint32_t *)0x40016c00u)
#define AUX_LIMIT (*(volatile uint32_t *)0x40016c18u)
#define FLASH_KEY (*(volatile uint32_t *)(FLASH_R_BASE + 0x28cu))
/* The top byte of the word at 0x1ffff7e8. It is read where the code reads it,
 * after the unlock sequence, as the factory image does. */
#define REVISION     (*(const volatile uint8_t *)0x1ffff7ebu)
#define ROM_PLL      0x1fffd00cu
#define PLL_MUL_MASK (RCC_CFGR_PLLMULL | (1u << 28))

typedef void (*PllSetup)(uint32_t multiplier, uint32_t latency, uint32_t, uint32_t);
typedef void (*PllSetup1C)(uint32_t latency, uint32_t, uint32_t);

uint32_t MH_RCC_PLLConfig(uint32_t source, uint32_t multiplier, uint8_t latency)
{
    AUX_CLOCK = 1;
    AUX_KEY = 0xa7d93a86;
    AUX_KEY = 0xab12dfcd;
    AUX_KEY = 0xcded3526;
    uint32_t limit = AUX_LIMIT;
    AUX_LIMIT = 0x200183ff;
    FLASH_KEY = 0xa5a5a5a5;

    /* The ROM entry changed its calling convention on revision 0x1c. */
    uint8_t revision = REVISION;
    if (revision == 0x1a || revision == 0x1b) {
        (*(PllSetup const volatile *)ROM_PLL)(multiplier, latency, 0, 1);
    } else if (revision == 0x1c) {
        RCC->CFGR &= ~PLL_MUL_MASK;
        RCC->CFGR |= multiplier;
        (*(PllSetup1C const volatile *)ROM_PLL)(latency, 0, 1);
    }

    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_PLLSRC | RCC_CFGR_PLLXTPRE)) | source;
    AUX_LIMIT = limit;
    AUX_KEY = 0x5826c579;
    AUX_KEY = 0x54ed2032;
    AUX_KEY = 0x3212cad9;
    FLASH_KEY = 0x5a5a5a5a;
    AUX_CLOCK = 0;
    return 1;
}
