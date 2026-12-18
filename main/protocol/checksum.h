#ifndef MAIN_CHECKSUM_H
#define MAIN_CHECKSUM_H

#include <stdint.h>

static inline uint8_t sum_bytes(const uint8_t *bytes, uint8_t length)
{
    uint8_t sum = 0;
    for (uint8_t i = 0; i < length; ++i)
        sum += bytes[i];
    return sum;
}

#endif
