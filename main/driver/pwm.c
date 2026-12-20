#include "pwm.h"
#include "mh2113.h"
#include <stm32f10x_gpio.h>

static RCC_ClocksTypeDef clocks;
PwmBuffers pwm_buffers;

static inline void pwm_base(TIM_TypeDef *timer, TIM_TimeBaseInitTypeDef *config, uint32_t frequency)
{
    TIM_TimeBaseStructInit(config);
    RCC_GetClocksFreq(&clocks);
    uint32_t pclk = timer == TIM1 ? clocks.PCLK2_Frequency : clocks.PCLK1_Frequency;
    uint32_t hz = pclk == clocks.SYSCLK_Frequency ? clocks.SYSCLK_Frequency : pclk * 2;
    uint32_t divider = hz / 8000000;
    config->TIM_Prescaler = divider - 1;
    config->TIM_Period = hz / divider / (frequency ? frequency : 1);
    config->TIM_ClockDivision = TIM_CKD_DIV1;
    config->TIM_CounterMode = TIM_CounterMode_Up;
    timer_base_init(timer, config);
    TIM_ARRPreloadConfig(timer, ENABLE);
}

void pwm_tim1_init(uint32_t frequency)
{
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_TIM1, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB, ENABLE);
    GPIO_InitTypeDef pin;
    pin.GPIO_Pin = GPIO_Pin_8;
    pin.GPIO_Speed = GPIO_Speed_50MHz;
    pin.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_Init(GPIOA, &pin);
    pin.GPIO_Pin = GPIO_Pin_15;
    GPIO_Init(GPIOB, &pin);

    TIM_TimeBaseInitTypeDef config;
    pwm_base(TIM1, &config, frequency);
    TIM_OCInitTypeDef oc;
    oc.TIM_OCMode = TIM_OCMode_PWM2;
    oc.TIM_OutputState = TIM_OutputState_Enable;
    oc.TIM_OutputNState = TIM_OutputNState_Disable;
    oc.TIM_Pulse = 0;
    oc.TIM_OCPolarity = TIM_OCPolarity_Low;
    oc.TIM_OCNPolarity = TIM_OCNPolarity_High;
    oc.TIM_OCIdleState = TIM_OCIdleState_Set;
    oc.TIM_OCNIdleState = TIM_OCNIdleState_Reset;
    timer_oc1_init(TIM1, &oc);
    TIM_OC1PreloadConfig(TIM1, TIM_OCPreload_Enable);
    oc.TIM_OutputState = TIM_OutputState_Disable;
    oc.TIM_OutputNState = TIM_OutputNState_Enable;
    TIM_OC3Init(TIM1, &oc);
    TIM_OC3PreloadConfig(TIM1, TIM_OCPreload_Enable);
    TIM_CtrlPWMOutputs(TIM1, ENABLE);
    TIM_Cmd(TIM1, ENABLE);
}

void pwm_tim4_init(uint32_t frequency)
{
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM4, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
    GPIO_InitTypeDef pin;
    pin.GPIO_Pin = GPIO_Pin_6 | GPIO_Pin_8;
    pin.GPIO_Speed = GPIO_Speed_50MHz;
    pin.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_Init(GPIOB, &pin);

    TIM_TimeBaseInitTypeDef config;
    pwm_base(TIM4, &config, frequency);
    TIM_OCInitTypeDef oc;
    oc.TIM_OCMode = TIM_OCMode_PWM2;
    oc.TIM_OutputState = TIM_OutputState_Enable;
    oc.TIM_OutputNState = TIM_OutputNState_Disable;
    oc.TIM_Pulse = 0;
    oc.TIM_OCPolarity = TIM_OCPolarity_Low;
    oc.TIM_OCNPolarity = TIM_OCNPolarity_Low;
    oc.TIM_OCIdleState = TIM_OCIdleState_Set;
    oc.TIM_OCNIdleState = TIM_OCNIdleState_Reset;
    timer_oc1_init(TIM4, &oc);
    TIM_OC1PreloadConfig(TIM4, TIM_OCPreload_Enable);
    TIM_OC3Init(TIM4, &oc);
    TIM_OC3PreloadConfig(TIM4, TIM_OCPreload_Enable);
    TIM_CCxCmd(TIM4, TIM_Channel_1, TIM_CCx_Disable);
    TIM_CCxCmd(TIM4, TIM_Channel_3, TIM_CCx_Disable);
    GPIO_ResetBits(GPIOB, GPIO_Pin_6 | GPIO_Pin_8);
    TIM_Cmd(TIM4, ENABLE);
}

void pwm_stop(uint8_t channel)
{
    switch (channel) {
        case 0:
            TIM_CCxCmd(TIM4, TIM_Channel_3, TIM_CCx_Disable);
            TIM4->CCR3 = 0;
            GPIO_ResetBits(GPIOB, GPIO_Pin_8);
            break;
        case 1:
            TIM_CCxCmd(TIM4, TIM_Channel_1, TIM_CCx_Disable);
            TIM4->CCR1 = 0;
            GPIO_ResetBits(GPIOB, GPIO_Pin_6);
            break;
        case 2:
            TIM1->CCR1 = TIM1->ARR + 1;
            break;
        case 3:
            TIM1->CCR3 = 0;
            break;
        default:
            break;
    }
}

void pwm_start(uint8_t channel, uint16_t frequency, uint16_t duty)
{
    switch (channel) {
        case 0:
            if (duty > 255)
                duty = 255;
            TIM4->CCR3 = (uint32_t)TIM4->ARR * duty / 255;
            TIM_CCxCmd(TIM4, TIM_Channel_3, TIM_CCx_Enable);
            break;
        case 1:
            if (duty > 255)
                duty = 255;
            TIM4->CCR1 = (uint32_t)TIM4->ARR * duty / 255;
            TIM_CCxCmd(TIM4, TIM_Channel_1, TIM_CCx_Enable);
            break;
        case 2:
            duty = duty > 255 ? 0 : 255 - duty;
            TIM1->CCR1 = (uint32_t)TIM1->ARR * duty / 255;
            TIM_Cmd(TIM1, ENABLE);
            break;
        case 3:
            if (duty > 255)
                duty = 255;
            TIM1->CCR3 = (uint32_t)TIM1->ARR * duty / 255;
            TIM_Cmd(TIM1, ENABLE);
            break;
        default:
            break;
    }
}
