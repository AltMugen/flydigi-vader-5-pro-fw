#ifndef MAIN_WAVEFORM_H
#define MAIN_WAVEFORM_H

#include <stdint.h>

typedef struct {
    uint8_t first, last;
    float min_hz, max_hz;
    float min_gain, max_gain;
    uint8_t wave, mode;
} RumbleBand;

typedef struct {
    uint16_t length;
    uint8_t samples[800];
    uint8_t reserved[2];
} Effect;

typedef struct {
    uint8_t min_x, max_x, min_y, max_y;
    uint8_t effect, gain;
} EffectRange;

typedef struct {
    uint8_t input, output;
} LevelPoint;

extern const RumbleBand low_band[10], high_band[10], motor_band[10];
extern const Effect *const effects[10];
extern const EffectRange short_effects[6], sustained_effects[21];
extern const LevelPoint strong_levels[13], weak_levels[13];

#endif
