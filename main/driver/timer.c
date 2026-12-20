/* TIM_TimeBaseInit and TIM_OC1Init of the peripheral library, without the
 * branches for TIM15 to TIM17, which the XL-density layout does not have: only
 * TIM1 and TIM8 get a repetition counter and complementary outputs. The configuration
 * is taken through a const pointer. */
#include "driver/timer.h"

void timer_base_init(TIM_TypeDef *timer, const TIM_TimeBaseInitTypeDef *config)
{
    uint16_t control = timer->CR1;
    if (timer == TIM1 || timer == TIM8 || timer == TIM2 || timer == TIM3 || timer == TIM4 ||
        timer == TIM5) {
        control &= ~(TIM_CR1_DIR | TIM_CR1_CMS);
        control |= config->TIM_CounterMode;
    }
    if (timer != TIM6 && timer != TIM7) {
        control &= ~TIM_CR1_CKD;
        control |= config->TIM_ClockDivision;
    }
    timer->CR1 = control;
    timer->ARR = config->TIM_Period;
    timer->PSC = config->TIM_Prescaler;
    if (timer == TIM1 || timer == TIM8)
        timer->RCR = config->TIM_RepetitionCounter;
    timer->EGR = TIM_PSCReloadMode_Immediate;
}

void timer_oc1_init(TIM_TypeDef *timer, const TIM_OCInitTypeDef *config)
{
    timer->CCER &= ~TIM_CCER_CC1E;
    uint16_t enable = timer->CCER;
    uint16_t control = timer->CR2;
    uint16_t mode = timer->CCMR1;

    mode &= ~(TIM_CCMR1_OC1M | TIM_CCMR1_CC1S);
    mode |= config->TIM_OCMode;
    enable &= ~TIM_CCER_CC1P;
    enable |= config->TIM_OCPolarity | config->TIM_OutputState;

    if (timer == TIM1 || timer == TIM8) {
        enable &= ~TIM_CCER_CC1NP;
        enable |= config->TIM_OCNPolarity;
        enable &= ~TIM_CCER_CC1NE;
        enable |= config->TIM_OutputNState;
        control &= ~(TIM_CR2_OIS1 | TIM_CR2_OIS1N);
        control |= config->TIM_OCIdleState | config->TIM_OCNIdleState;
    }
    timer->CR2 = control;
    timer->CCMR1 = mode;
    timer->CCR1 = config->TIM_Pulse;
    timer->CCER = enable;
}
