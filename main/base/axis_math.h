#ifndef MAIN_AXIS_MATH_H
#define MAIN_AXIS_MATH_H

#include <stdint.h>

static inline uint32_t integer_sqrt(uint32_t value)
{
    uint32_t root = 0;
    uint32_t bit = 1u << 30;
    while (bit > value)
        bit >>= 2;
    while (bit) {
        if (value >= root + bit) {
            value -= root + bit;
            root = (root >> 1) + bit;
        } else {
            root >>= 1;
        }
        bit >>= 2;
    }
    return root;
}

/* The magnitude of an axis value. INT16_MIN gives 32768, which is why the
 * result is unsigned. */
static inline uint16_t abs16(int16_t value)
{
    return value < 0 ? (uint16_t)-(int32_t)value : (uint16_t)value;
}

static inline int16_t clamp_axis(int32_t value)
{
    if (value > INT16_MAX)
        return INT16_MAX;
    if (value < INT16_MIN)
        return INT16_MIN;
    return (int16_t)value;
}

static inline int8_t clamp_mouse(int16_t value)
{
    if (value > INT8_MAX)
        return INT8_MAX;
    if (value < INT8_MIN)
        return INT8_MIN;
    return (int8_t)value;
}

#endif
