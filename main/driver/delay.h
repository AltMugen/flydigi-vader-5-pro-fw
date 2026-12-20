#ifndef MAIN_DELAY_H
#define MAIN_DELAY_H

/* ticks() and delay_ms(), which delay.c provides for every layer. */
#include "base/clock.h"
#include <stdint.h>

void delay_init(void);
/* Count one millisecond; the timebase calls it from its interrupt. */
void tick_isr(void);

#endif
