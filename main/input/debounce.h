#ifndef MAIN_DEBOUNCE_H
#define MAIN_DEBOUNCE_H

#include <stdint.h>

typedef struct {
    uint8_t low, high, value;
} Debounce;

void debounce_init(Debounce *button);
uint8_t debounce(Debounce *button, uint8_t pressed);

#endif
