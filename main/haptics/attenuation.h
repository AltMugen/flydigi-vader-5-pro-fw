#ifndef MAIN_HAPTICS_ATTENUATION_H
#define MAIN_HAPTICS_ATTENUATION_H

#include <stdint.h>

/* The last 15 counts of trigger travel reduce the amplitude from 100% to 70%. */
static inline uint32_t end_stop_gain(uint8_t position)
{
    if (position <= 240)
        return 100;
    if (position >= 255)
        return 70;
    uint32_t delta = position - 240u;
    return 100 - delta * 30 / 15;
}

static inline void attenuate(uint8_t *samples, uint32_t percent, unsigned count)
{
    if (percent != 100) {
        for (unsigned i = 0; i < count; ++i) {
            int16_t value = (int16_t)((samples[i] - 128) * (int)percent / 100 + 128);
            if (value > 255)
                value = 255;
            if (value < 0)
                value = 0;
            samples[i] = value;
        }
    }
}

static inline void attenuate_triggers(uint8_t *left, uint8_t *right, uint8_t lt, uint8_t rt,
                                      unsigned count)
{
    uint32_t lg = end_stop_gain(lt);
    uint32_t rg = end_stop_gain(rt);
    attenuate(left, lg, count);
    attenuate(right, rg, count);
}

#endif
