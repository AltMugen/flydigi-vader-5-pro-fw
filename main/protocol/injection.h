#ifndef MAIN_INJECTION_H
#define MAIN_INJECTION_H

#include <stdint.h>

uint8_t inject(uint8_t group, uint8_t op, const uint8_t *data, uint8_t size, uint8_t *out,
               uint8_t capacity, uint8_t *written);

#endif
