#include "motor.h"
#include "waveform.h"
#include <stm32f10x.h>
#include <string.h>

enum { BUFFER_LENGTH = 160, CARRIER_HZ = 60, DEFAULT_HZ = 440 };

typedef struct {
    Wave wave;
    uint32_t pending;
    Wave next;
    uint32_t phase, step;
    uint32_t carrier, carrier_step;
    int16_t amplitude;
    int burst, gap, period, position;
    uint16_t *buffer;
    uint16_t length, reload;
} Tone;

static struct {
    int initialized;
    uint32_t rate;
    ToneConfig config;
    Tone channels[2];
} tones;

static uint16_t left_buffer[BUFFER_LENGTH], right_buffer[BUFFER_LENGTH];

static uint32_t phase_step(uint32_t hz)
{
    return ((uint64_t)hz << 32) / tones.rate;
}

static void set_period(Tone *tone, float hz)
{
    tone->burst = (int)(tones.rate * 2 / 60.0f);
    int gap = (int)((60.0f / hz - 1.0f) * tone->burst + 0.5f);
    tone->gap = gap < 0 ? 0 : gap;
    tone->period = tone->burst + tone->gap;
    tone->position = 0;
}

/* Apply a pending change when the phase accumulator rolls over. */
void render_tone(Tone *tone)
{
    tone->wave.hz = tone->next.hz;
    tone->wave.gain = tone->next.gain;
    tone->wave.flags = tone->next.flags;
    tone->wave.shape = tone->next.shape;
    tone->pending = 0;
    tone->amplitude = tone->wave.gain * 32767 + 0.5f;
    tone->phase = 0;
    tone->carrier = 0;
    tone->step = phase_step(tone->wave.hz);
    tone->carrier_step = phase_step(CARRIER_HZ);
    if (tone->wave.flags == 1 && tone->wave.hz <= CARRIER_HZ)
        set_period(tone, tone->wave.hz);
}

static inline void fill_buffer(Tone *tone, uint16_t *buffer, uint16_t length, uint16_t reload)
{
    if (tone && buffer) {
        uint32_t phase = tone->phase;
        uint32_t step = tone->step;
        int16_t amplitude = tone->amplitude;
        for (uint16_t j = 0; j < length; ++j) {
            int16_t raw = wave_sample(tone->wave.shape, phase >> 16);
            int sample = raw * amplitude >> 15;
            int value = sample + 32768;
            if (value > 65535)
                value = 65535;
            buffer[j] = (int32_t)((uint32_t)value * reload) >> 16;

            phase += step;
            if (phase < step && tone->pending) {
                render_tone(tone);
                phase = tone->phase;
                step = tone->step;
                amplitude = tone->amplitude;
            }
        }
        tone->phase = phase;
    }
}

static inline void init_oscillator(Tone *tone)
{
    tone->amplitude = tone->wave.gain * 32767 + 0.5f;
    tone->step = phase_step(DEFAULT_HZ);
    tone->carrier_step = phase_step(CARRIER_HZ);
    set_period(tone, CARRIER_HZ);
}

int tone_init(const ToneConfig *config)
{
    if (!config)
        return -1;
    if (!config->sample_rate || !config->length)
        return -2;
    if (config->length > BUFFER_LENGTH)
        return -3;

    memset(&tones, 0, sizeof tones);
    tones.config = *config;
    tones.rate = config->sample_rate;

    for (int i = 0; i < 2; ++i) {
        Tone *tone = &tones.channels[i];
        tone->buffer = i ? right_buffer : left_buffer;
        tone->reload = TIM8->ARR;
        tone->length = config->length;
        memset(tone->buffer, 0, tone->length * sizeof(uint16_t));
        tone->wave.hz = DEFAULT_HZ;
        tone->wave.gain = 0.5f;
        tone->wave.flags = 0;
        tone->wave.shape = 0;
        init_oscillator(tone);
        fill_buffer(tone, tone->buffer, tone->length, tone->reload);
    }
    tones.initialized = 1;
    return 0;
}

int tone_status(void)
{
    return tones.initialized ? 0 : -1;
}
