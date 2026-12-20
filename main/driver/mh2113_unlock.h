#ifndef MAIN_MH2113_UNLOCK_H
#define MAIN_MH2113_UNLOCK_H

#include <stm32f10x.h>

/* Set the PLL source and multiplier through the routine in the MH2113's ROM.
 * The multiplier may carry the extra high bit that the STM32 does not have. */
uint32_t MH_RCC_PLLConfig(uint32_t source, uint32_t multiplier, uint8_t latency);
void aux_disable(void);
void aux_clock(FunctionalState state);

#endif
