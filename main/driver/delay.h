#ifndef MAIN_DELAY_H
#define MAIN_DELAY_H

#include "base/clock.h"
#include <stdint.h>

void delay_init(void);
void tick_isr(void);

#endif
