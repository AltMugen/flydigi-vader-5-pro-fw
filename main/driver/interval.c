#include "startup/interrupts.h"
#include "interval.h"
#include "mh2113.h"
#include <misc.h>

typedef void (*Callback)(void);
static Callback tim2, tim3, tim5, tim6, tim7;

void TIM2_IRQHandler(void)
{
    if (TIM2->SR & TIM_FLAG_Update) {
        TIM_ClearITPendingBit(TIM2, TIM_IT_Update);
        tim2();
    }
}

void TIM3_IRQHandler(void)
{
    if (TIM3->SR & TIM_FLAG_Update) {
        TIM_ClearITPendingBit(TIM3, TIM_IT_Update);
        tim3();
    }
}

void TIM5_IRQHandler(void)
{
    if (TIM5->SR & TIM_FLAG_Update) {
        TIM_ClearITPendingBit(TIM5, TIM_IT_Update);
        tim5();
    }
}

void TIM6_IRQHandler(void)
{
    if (TIM6->SR & TIM_FLAG_Update) {
        TIM_ClearITPendingBit(TIM6, TIM_IT_Update);
        tim6();
    }
}

void TIM7_IRQHandler(void)
{
    if (TIM7->SR & TIM_FLAG_Update) {
        TIM_ClearITPendingBit(TIM7, TIM_IT_Update);
        tim7();
    }
}

int timer_enable(TIM_TypeDef *timer, uint32_t period, Callback callback)
{
    if (!callback || period < 2 || period > 65535)
        return -1;
    timer->ARR = period - 1;
    if (timer == TIM2)
        tim2 = callback;
    else if (timer == TIM3)
        tim3 = callback;
    else if (timer == TIM5)
        tim5 = callback;
    else if (timer == TIM6)
        tim6 = callback;
    else if (timer == TIM7)
        tim7 = callback;
    else
        return -2;

    TIM_Cmd(timer, ENABLE);
    return 0;
}

void timer_prepare(TIM_TypeDef *timer)
{
    if (timer == TIM2)
        RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);
    else if (timer == TIM3)
        RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM3, ENABLE);
    else if (timer == TIM5)
        RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM5, ENABLE);
    else if (timer == TIM6)
        RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM6, ENABLE);
    if (timer == TIM7)
        RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM7, ENABLE);

    TIM_TimeBaseInitTypeDef config;
    TIM_TimeBaseStructInit(&config);
    config.TIM_Period = 999;

    RCC_ClocksTypeDef clocks;
    RCC_GetClocksFreq(&clocks);
    uint8_t mul1 = clocks.PCLK1_Frequency == clocks.SYSCLK_Frequency ? 1 : 2;
    uint8_t mul2 = clocks.PCLK2_Frequency == clocks.SYSCLK_Frequency ? 1 : 2;
    uint32_t hz;
    if ((timer != TIM8) & (timer != TIM9) & (timer != TIM10) & (timer != TIM11))
        hz = mul1 * clocks.PCLK1_Frequency;
    else
        hz = mul2 * clocks.PCLK2_Frequency;
    config.TIM_Prescaler = hz / 1000000 - 1;
    config.TIM_ClockDivision = TIM_CKD_DIV1;
    config.TIM_CounterMode = TIM_CounterMode_Up;
    timer_base_init(timer, &config);
    TIM_ARRPreloadConfig(timer, ENABLE);
    TIM_ITConfig(timer, TIM_IT_Update, ENABLE);
    TIM_ClearFlag(timer, TIM_FLAG_Update);

    NVIC_InitTypeDef irq;
    if (timer == TIM2)
        irq.NVIC_IRQChannel = TIM2_IRQn;
    else if (timer == TIM3)
        irq.NVIC_IRQChannel = TIM3_IRQn;
    else if (timer == TIM5)
        irq.NVIC_IRQChannel = TIM5_IRQn;
    else if (timer == TIM6)
        irq.NVIC_IRQChannel = TIM6_IRQn;
    else if (timer == TIM7)
        irq.NVIC_IRQChannel = TIM7_IRQn;
    irq.NVIC_IRQChannelPreemptionPriority = 0;
    irq.NVIC_IRQChannelSubPriority = 0;
    irq.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&irq);
}
