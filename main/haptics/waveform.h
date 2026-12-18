#ifndef MAIN_WAVEFORM_H
#define MAIN_WAVEFORM_H

#include <stdint.h>

typedef struct {
    uint8_t first, last;
    float min_hz, max_hz;
    float min_gain, max_gain;
    uint8_t flags, shape;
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

extern const Effect *const effects[10];
extern const EffectRange short_effects[6], sustained_effects[21];
extern const LevelPoint strong_levels[13], weak_levels[13];

typedef struct {
    float hz, gain;
    uint8_t flags, shape;
} Wave;

int bands_init(void);
void reset_bands(void);
int lookup_band(uint8_t channel, uint8_t level, Wave *out);
int16_t render_band(uint8_t channel, uint8_t level, uint32_t rate, uint32_t *phase);
int16_t wave_sample(uint8_t shape, uint32_t phase);
int16_t render_wave(uint8_t shape, float hz, float gain, uint32_t rate, uint32_t *phase);

#endif
