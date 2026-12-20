/* MH2113 registers outside the standard STM32 peripheral map: the control
 * block that the PLL setup unlocks with key words, and the auxiliary device. */
#include "driver/mh2113_unlock.h"
#include <stddef.h>

typedef struct {
    uint32_t key; /* takes the key words below */
    uint32_t reserved0[5];
    uint32_t limit;
    uint32_t reserved1[44];
    uint32_t gate; /* bit 0 gates the auxiliary device */
} AuxControl;

_Static_assert(offsetof(AuxControl, limit) == 0x18, "AuxControl.limit offset");
_Static_assert(offsetof(AuxControl, gate) == 0xcc, "AuxControl.gate offset");

typedef struct {
    uint32_t control;
    uint32_t reserved[2];
    uint32_t mask;
} AuxDevice;

#define AUX_CLOCK (*(volatile uint32_t *)(RCC_BASE + 0xf0))
#define AUX_CTRL  ((volatile AuxControl *)0x40016c00u)
#define AUX       ((volatile AuxDevice *)0x50060800u)
#define FLASH_KEY (*(volatile uint32_t *)(FLASH_R_BASE + 0x28cu))
/* The top byte of the word at 0x1ffff7e8. It is read where the code reads it,
 * after the unlock sequence, as the factory image does. */
#define REVISION     (*(const volatile uint8_t *)0x1ffff7ebu)
#define ROM_PLL      0x1fffd00cu
#define PLL_MUL_MASK (RCC_CFGR_PLLMULL | (1u << 28))

/* The factory image writes these three words to the key register before it
 * changes the PLL, and the same words inverted afterwards. */
#define UNLOCK_KEY_1 0xa7d93a86u
#define UNLOCK_KEY_2 0xab12dfcdu
#define UNLOCK_KEY_3 0xcded3526u
#define LOCK_KEY_1   0x5826c579u
#define LOCK_KEY_2   0x54ed2032u
#define LOCK_KEY_3   0x3212cad9u

_Static_assert(LOCK_KEY_1 == (uint32_t)~UNLOCK_KEY_1, "lock key 1 is the inverted unlock key");
_Static_assert(LOCK_KEY_2 == (uint32_t)~UNLOCK_KEY_2, "lock key 2 is the inverted unlock key");
_Static_assert(LOCK_KEY_3 == (uint32_t)~UNLOCK_KEY_3, "lock key 3 is the inverted unlock key");

/* Written to the flash key register around the ROM routine. */
#define FLASH_KEY_ENTER 0xa5a5a5a5u
#define FLASH_KEY_LEAVE 0x5a5a5a5au
/* The factory image holds this value in the limit register while the ROM
 * routine runs and puts the old one back afterwards. */
#define LIMIT_FOR_PLL 0x200183ffu

#define REVISION_1A 0x1a
#define REVISION_1B 0x1b
#define REVISION_1C 0x1c

typedef void (*PllSetup)(uint32_t multiplier, uint32_t latency, uint32_t, uint32_t);
typedef void (*PllSetup1C)(uint32_t latency, uint32_t, uint32_t);

uint32_t MH_RCC_PLLConfig(uint32_t source, uint32_t multiplier, uint8_t latency)
{
    AUX_CLOCK = 1;
    AUX_CTRL->key = UNLOCK_KEY_1;
    AUX_CTRL->key = UNLOCK_KEY_2;
    AUX_CTRL->key = UNLOCK_KEY_3;
    uint32_t limit = AUX_CTRL->limit;
    AUX_CTRL->limit = LIMIT_FOR_PLL;
    FLASH_KEY = FLASH_KEY_ENTER;

    /* The ROM entry changed its calling convention on revision 0x1c. */
    uint8_t revision = REVISION;
    if (revision == REVISION_1A || revision == REVISION_1B) {
        (*(PllSetup const volatile *)ROM_PLL)(multiplier, latency, 0, 1);
    } else if (revision == REVISION_1C) {
        RCC->CFGR &= ~PLL_MUL_MASK;
        RCC->CFGR |= multiplier;
        (*(PllSetup1C const volatile *)ROM_PLL)(latency, 0, 1);
    }

    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_PLLSRC | RCC_CFGR_PLLXTPRE)) | source;
    AUX_CTRL->limit = limit;
    AUX_CTRL->key = LOCK_KEY_1;
    AUX_CTRL->key = LOCK_KEY_2;
    AUX_CTRL->key = LOCK_KEY_3;
    FLASH_KEY = FLASH_KEY_LEAVE;
    AUX_CLOCK = 0;
    return 1;
}

void aux_disable(void)
{
    AUX->mask &= ~0xf000u;
    AUX->control &= ~1u;
}

void aux_clock(FunctionalState state)
{
    if (state != DISABLE) {
        AUX_CLOCK = 1;
        /* Only the last word of the unlock sequence, as the factory image writes it. */
        AUX_CTRL->key = UNLOCK_KEY_3;
        AUX_CTRL->gate |= 1;
    } else {
        AUX_CLOCK = 0;
        AUX_CTRL->gate &= ~1u;
    }
}
