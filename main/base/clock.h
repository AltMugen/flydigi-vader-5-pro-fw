#ifndef MAIN_CLOCK_H
#define MAIN_CLOCK_H

#include <stdint.h>

/* Milliseconds since start, and a blocking wait. The board's tick timer
 * provides both. */
uint32_t ticks(void);
void delay_ms(uint32_t ms);

#endif
