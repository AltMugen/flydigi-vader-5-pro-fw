#ifndef MAIN_DELAY_H
#define MAIN_DELAY_H

#include <stdint.h>

void delay_ms(uint32_t ms);
void delay_init(void);
uint32_t ticks(void);
void tick_isr(void);

#endif
