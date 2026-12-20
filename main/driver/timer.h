#ifndef MAIN_TIMER_H
#define MAIN_TIMER_H

#include <stm32f10x_tim.h>

/* The MH2113 shares the STM32F10x XL timer layout. These stand in for
 * TIM_TimeBaseInit and TIM_OC1Init of the peripheral library. */
void timer_base_init(TIM_TypeDef *timer, const TIM_TimeBaseInitTypeDef *config);
void timer_oc1_init(TIM_TypeDef *timer, const TIM_OCInitTypeDef *config);

#endif
