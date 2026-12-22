#include "driver/pwm.h"
#include "base/ram_code.h"
#include "driver/board_pins.h"
#include "driver/timer.h"
#include <stm32f10x_gpio.h>
#include <stm32f10x_rcc.h>
#include <stdbool.h>

enum { DUTY_MAX = 255, COUNTER_HZ = 8000000, FREQUENCY_HZ = 200 };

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

static void output_pins(GPIO_TypeDef *port, uint16_t pins)
{
    GPIO_InitTypeDef pin;
    pin.GPIO_Pin = pins;
    pin.GPIO_Speed = GPIO_Speed_50MHz;
    pin.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_Init(port, &pin);
}

/* Every timer counts at COUNTER_HZ, whatever its bus clock is. */
static void pwm_base(TIM_TypeDef *timer, uint32_t frequency)
{
    TIM_TimeBaseInitTypeDef config;
    TIM_TimeBaseStructInit(&config);
    RCC_GetClocksFreq(&clocks);
    uint32_t pclk = timer == TIM1 ? clocks.PCLK2_Frequency : clocks.PCLK1_Frequency;
    uint32_t hz = pclk == clocks.SYSCLK_Frequency ? clocks.SYSCLK_Frequency : pclk * 2;
    uint32_t divider = hz / COUNTER_HZ;
    config.TIM_Prescaler = divider - 1;
    config.TIM_Period = hz / divider / (frequency ? frequency : 1);
    config.TIM_ClockDivision = TIM_CKD_DIV1;
    config.TIM_CounterMode = TIM_CounterMode_Up;
    timer_base_init(timer, &config);
    TIM_ARRPreloadConfig(timer, ENABLE);
}

/* The settings every output shares: PWM mode 2 from zero duty on the direct
 * output. The timers differ in the polarity of the complementary output. */
static TIM_OCInitTypeDef output_config(uint16_t complementary_polarity)
{
    TIM_OCInitTypeDef oc;
    oc.TIM_OCMode = TIM_OCMode_PWM2;
    oc.TIM_OutputState = TIM_OutputState_Enable;
    oc.TIM_OutputNState = TIM_OutputNState_Disable;
    oc.TIM_Pulse = 0;
    oc.TIM_OCPolarity = TIM_OCPolarity_Low;
    oc.TIM_OCNPolarity = complementary_polarity;
    oc.TIM_OCIdleState = TIM_OCIdleState_Set;
    oc.TIM_OCNIdleState = TIM_OCNIdleState_Reset;
    return oc;
}

static void pwm_tim1_init(uint32_t frequency)
{
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_TIM1, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB, ENABLE);
    output_pins(GPIOA, GPIO_Pin_8);
    output_pins(GPIOB, GPIO_Pin_15);

    pwm_base(TIM1, frequency);
    TIM_OCInitTypeDef oc = output_config(TIM_OCNPolarity_High);
    timer_oc1_init(TIM1, &oc);
    TIM_OC1PreloadConfig(TIM1, TIM_OCPreload_Enable);
    oc.TIM_OutputState = TIM_OutputState_Disable;
    oc.TIM_OutputNState = TIM_OutputNState_Enable;
    TIM_OC3Init(TIM1, &oc);
    TIM_OC3PreloadConfig(TIM1, TIM_OCPreload_Enable);
    TIM_CtrlPWMOutputs(TIM1, ENABLE);
    TIM_Cmd(TIM1, ENABLE);
}

static void pwm_tim4_init(uint32_t frequency)
{
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM4, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
    output_pins(GPIOB, GPIO_Pin_6 | GPIO_Pin_8);

    pwm_base(TIM4, frequency);
    TIM_OCInitTypeDef oc = output_config(TIM_OCNPolarity_Low);
    timer_oc1_init(TIM4, &oc);
    TIM_OC1PreloadConfig(TIM4, TIM_OCPreload_Enable);
    TIM_OC3Init(TIM4, &oc);
    TIM_OC3PreloadConfig(TIM4, TIM_OCPreload_Enable);
    TIM_CCxCmd(TIM4, TIM_Channel_1, TIM_CCx_Disable);
    TIM_CCxCmd(TIM4, TIM_Channel_3, TIM_CCx_Disable);
    GPIO_ResetBits(GPIOB, GPIO_Pin_6 | GPIO_Pin_8);
    TIM_Cmd(TIM4, ENABLE);
}

RAM_CODE void pwm_stop(PwmChannel channel)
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

RAM_CODE void pwm_start(PwmChannel channel, uint16_t duty)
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

void pwm_stop_grips(void)
{
    pwm_stop(PWM_GRIP_LEFT);
    pwm_stop(PWM_GRIP_RIGHT);
}

void pwm_init(void)
{
    pwm_tim1_init(FREQUENCY_HZ);
    pwm_tim4_init(FREQUENCY_HZ);
    pwm_start(PWM_GRIP_LEFT, 0);
    pwm_start(PWM_GRIP_RIGHT, 0);
    pwm_stop(PWM_TRIGGER_RIGHT);
    pwm_stop(PWM_TRIGGER_LEFT);
    GPIO_WriteBit(PIN_STANDBY_0, Bit_SET);
}
