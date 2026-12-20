#ifndef MAIN_CLOCK_H
#define MAIN_CLOCK_H

#include <stdint.h>

/* Provided by the board. */

/* Milliseconds since the 1 kHz interrupt started. */
uint32_t ticks(void);
/* A blocking wait. Needs no interrupt. */
void delay_ms(uint32_t ms);

#endif
