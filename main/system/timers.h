#ifndef MAIN_TIMERS_H
#define MAIN_TIMERS_H

#include <stdint.h>

typedef void (*TimerCallback)(void);

typedef struct {
    uint8_t id;
    uint32_t period;
    TimerCallback callback;
} TimerConfig;

int timer_init(uint8_t id);
int timer_start(const TimerConfig *config);

#endif
