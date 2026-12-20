#ifndef MAIN_DEBOUNCE_H
#define MAIN_DEBOUNCE_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t low, high, value;
} Debounce;

void debounce_init(Debounce *button);
/* The settled level, UINT8_MAX until there is one. */
uint8_t debounce(Debounce *button, bool pressed);

#endif
