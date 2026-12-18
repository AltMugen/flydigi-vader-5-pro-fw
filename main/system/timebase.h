#ifndef MAIN_TIMEBASE_H
#define MAIN_TIMEBASE_H

#include <stdint.h>

typedef struct {
    volatile uint16_t elapsed;
    uint8_t ms5;
    uint8_t ms10;
    uint8_t ms500;
    uint8_t second;
} Timebase;

extern Timebase timebase;
void timebase_init(void);

#endif
