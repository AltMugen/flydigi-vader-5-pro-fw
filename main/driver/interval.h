#ifndef MAIN_INTERVAL_H
#define MAIN_INTERVAL_H

#include <stm32f10x_tim.h>

void timer_prepare(TIM_TypeDef *timer);
int timer_enable(TIM_TypeDef *timer, uint32_t period, void (*callback)(void));

#endif
