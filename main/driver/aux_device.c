#include "mh2113.h"

/* These register blocks are outside the standard STM32 peripheral map. */
typedef struct {
    uint32_t key;
    uint32_t reserved[50];
    uint32_t gate;
} AuxControl;

typedef struct {
    uint32_t control;
    uint32_t reserved[2];
    uint32_t mask;
} AuxDevice;

#define AUX_CLOCK (*(volatile uint32_t *)(RCC_BASE + 0xf0))
#define AUX_CTRL  ((volatile AuxControl *)0x40016c00u)
#define AUX       ((volatile AuxDevice *)0x50060800u)

void aux_disable(void)
{
    AUX->mask &= ~0xf000u;
    AUX->control &= ~1u;
}

void aux_clock(FunctionalState state)
{
    if (state != DISABLE) {
        AUX_CLOCK = 1;
        AUX_CTRL->key = 0xcded3526;
        AUX_CTRL->gate |= 1;
    } else {
        AUX_CLOCK = 0;
        AUX_CTRL->gate &= ~1u;
    }
}
