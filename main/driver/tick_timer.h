#ifndef MAIN_TICK_TIMER_H
#define MAIN_TICK_TIMER_H

#include <stdbool.h>
#include <stdint.h>

/* The timers that have an interrupt handler in the vector table. */
typedef enum {
    TICK_TIMER_2,
    TICK_TIMER_3,
    TICK_TIMER_5,
    TICK_TIMER_6,
    TICK_TIMER_7,
    TICK_TIMERS,
} TickTimer;

/* Runs in the timer's interrupt. */
typedef void (*TimerCallback)(void);

/* Clock the timer, make it count microseconds and enable its interrupt. */
void tick_timer_init(TickTimer id);
/* Call callback every period_us, 2 to 65535. Returns false and changes
 * nothing when the period is out of range or there is no callback. */
bool tick_timer_start(TickTimer id, uint32_t period_us, TimerCallback callback);

#endif
