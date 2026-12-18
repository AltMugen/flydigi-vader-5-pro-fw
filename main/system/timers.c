#include "timers.h"
#include "driver/mh2113.h"

typedef struct {
    uint8_t id;
    TIM_TypeDef *timer;
} Timer;

Timer timers[] = {
    {0, TIM2},
    {1, TIM3},
    {2, TIM6},
};

void timer_prepare(TIM_TypeDef *timer);
int timer_enable(TIM_TypeDef *timer, uint32_t period, TimerCallback callback);

static TIM_TypeDef *find_timer(uint8_t id)
{
    for (unsigned i = 0; i < sizeof timers / sizeof *timers; ++i)
        if (timers[i].id == id)
            return timers[i].timer;
    return 0;
}

int timer_init(uint8_t id)
{
    TIM_TypeDef *timer = find_timer(id);
    if (!timer)
        return 2;
    timer_prepare(timer);
    return 0;
}

int timer_start(const TimerConfig *config)
{
    TIM_TypeDef *timer = find_timer(config->id);
    if (!timer)
        return 2;
    timer_enable(timer, config->period, config->callback);
    return 0;
}
