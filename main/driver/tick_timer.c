/* The five basic timers that can call a function at a fixed interval. Each
 * counts microseconds and raises its update interrupt once a period. */
#include "driver/tick_timer.h"
#include "driver/irq.h"
#include "driver/timer.h"
#include "startup/interrupts.h"
#include <stm32f10x_rcc.h>

enum {
    COUNT_HZ = 1000000, /* one count is a microsecond */
    MIN_PERIOD_US = 2,
    MAX_PERIOD_US = 65535, /* the reload register holds 16 bits */
    /* What the counter reloads with until tick_timer_start sets the period. */
    DEFAULT_RELOAD = 999,
};

typedef struct {
    TIM_TypeDef *timer;
    uint32_t clock; /* its bit in the APB1 clock enable register */
    IRQn_Type irq;
} TimerPort;

static const TimerPort ports[TICK_TIMERS] = {
    [TICK_TIMER_2] = {TIM2, RCC_APB1Periph_TIM2, TIM2_IRQn},
    [TICK_TIMER_3] = {TIM3, RCC_APB1Periph_TIM3, TIM3_IRQn},
    [TICK_TIMER_5] = {TIM5, RCC_APB1Periph_TIM5, TIM5_IRQn},
    [TICK_TIMER_6] = {TIM6, RCC_APB1Periph_TIM6, TIM6_IRQn},
    [TICK_TIMER_7] = {TIM7, RCC_APB1Periph_TIM7, TIM7_IRQn},
};

/* Set by tick_timer_start and called from the timer's interrupt. */
static TimerCallback callbacks[TICK_TIMERS];

static void timer_irq(TickTimer id)
{
    TIM_TypeDef *timer = ports[id].timer;
    if (timer->SR & TIM_FLAG_Update) {
        TIM_ClearITPendingBit(timer, TIM_IT_Update);
        callbacks[id]();
    }
}

void TIM2_IRQHandler(void)
{
    timer_irq(TICK_TIMER_2);
}

void TIM3_IRQHandler(void)
{
    timer_irq(TICK_TIMER_3);
}

void TIM5_IRQHandler(void)
{
    timer_irq(TICK_TIMER_5);
}

void TIM6_IRQHandler(void)
{
    timer_irq(TICK_TIMER_6);
}

void TIM7_IRQHandler(void)
{
    timer_irq(TICK_TIMER_7);
}

bool tick_timer_start(TickTimer id, uint32_t period_us, TimerCallback callback)
{
    if (!callback || period_us < MIN_PERIOD_US || period_us > MAX_PERIOD_US)
        return false;
    TIM_TypeDef *timer = ports[id].timer;
    timer->ARR = period_us - 1;
    callbacks[id] = callback;
    TIM_Cmd(timer, ENABLE);
    return true;
}

uint16_t tick_timer_count(TickTimer id, bool *pending)
{
    TIM_TypeDef *timer = ports[id].timer;
    uint16_t count = timer->CNT;
    *pending = (timer->SR & TIM_FLAG_Update) != 0;
    return count;
}

void tick_timer_init(TickTimer id)
{
    const TimerPort *port = &ports[id];
    RCC_APB1PeriphClockCmd(port->clock, ENABLE);

    TIM_TimeBaseInitTypeDef config;
    TIM_TimeBaseStructInit(&config);
    config.TIM_Period = DEFAULT_RELOAD;

    /* A timer on APB1 is clocked at twice the bus rate when the bus is divided. */
    RCC_ClocksTypeDef clocks;
    RCC_GetClocksFreq(&clocks);
    uint8_t multiplier = clocks.PCLK1_Frequency == clocks.SYSCLK_Frequency ? 1 : 2;
    uint32_t hz = multiplier * clocks.PCLK1_Frequency;
    config.TIM_Prescaler = hz / COUNT_HZ - 1;
    config.TIM_ClockDivision = TIM_CKD_DIV1;
    config.TIM_CounterMode = TIM_CounterMode_Up;
    timer_base_init(port->timer, &config);
    TIM_ARRPreloadConfig(port->timer, ENABLE);
    TIM_ITConfig(port->timer, TIM_IT_Update, ENABLE);
    TIM_ClearFlag(port->timer, TIM_FLAG_Update);

    irq_enable(port->irq, IRQ_PRIORITY_TICK_TIMER);
}
