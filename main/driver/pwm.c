#include "pwm.h"
#include "mh2113.h"
#include <stm32f10x_gpio.h>
#include <stdbool.h>

enum { DUTY_MAX = 255 };

/* A trigger output is gated: stopping it disconnects the timer channel and
 * drives the pin low. A grip output stays connected and stops on its compare
 * value alone. The left grip is on TIM1's direct output and the right grip on
 * a complementary one with the same polarity setting, so the left grip's duty
 * is counted from the other end and it is off one count past the period. */
typedef struct {
    TIM_TypeDef *timer;
    volatile uint16_t *compare;
    uint16_t channel;  /* TIM_Channel_x, used by the gated outputs only. */
    uint16_t gate_pin; /* On port B. Zero for an output that is not gated. */
    bool inverted;
} PwmOutput;

static const PwmOutput outputs[PWM_CHANNELS] = {
    [PWM_TRIGGER_LEFT] = {TIM4, &TIM4->CCR3, TIM_Channel_3, GPIO_Pin_8, false},
    [PWM_TRIGGER_RIGHT] = {TIM4, &TIM4->CCR1, TIM_Channel_1, GPIO_Pin_6, false},
    [PWM_GRIP_LEFT] = {TIM1, &TIM1->CCR1, TIM_Channel_1, 0, true},
    [PWM_GRIP_RIGHT] = {TIM1, &TIM1->CCR3, TIM_Channel_3, 0, false},
};

static RCC_ClocksTypeDef clocks;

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
    if (channel >= PWM_CHANNELS)
        return;
    const PwmOutput *output = &outputs[channel];
    if (output->gate_pin)
        TIM_CCxCmd(output->timer, output->channel, TIM_CCx_Disable);
    *output->compare = output->inverted ? (uint16_t)(output->timer->ARR + 1) : 0;
    if (output->gate_pin)
        GPIO_ResetBits(GPIOB, output->gate_pin);
}

void pwm_start(uint8_t channel, uint16_t duty)
{
    if (channel >= PWM_CHANNELS)
        return;
    const PwmOutput *output = &outputs[channel];
    if (duty > DUTY_MAX)
        duty = DUTY_MAX;
    if (output->inverted)
        duty = DUTY_MAX - duty;
    *output->compare = (uint32_t)output->timer->ARR * duty / DUTY_MAX;
    if (output->gate_pin)
        TIM_CCxCmd(output->timer, output->channel, TIM_CCx_Enable);
    else
        TIM_Cmd(output->timer, ENABLE);
}
