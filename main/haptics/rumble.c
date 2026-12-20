#include "channels.h"
#include "waveform.h"
#include <stdbool.h>

static uint8_t triggers[2], thresholds[2], grips[2];
static uint32_t lt_phase, rt_phase, left_phase, right_phase;

void rumble_init(void)
{
    triggers[0] = triggers[1] = 0;
    thresholds[0] = thresholds[1] = 6;
    grips[0] = grips[1] = 0;
    lt_phase = 0;
    rt_phase = 0;
    left_phase = 0;
    right_phase = 0;
}

void configure_trigger_wave(uint8_t side, uint8_t mode, uint8_t level, uint8_t threshold)
{
    if (side > 1)
        return;
    triggers[side] = mode;
    thresholds[side] = threshold;
    if (side == 0)
        lt_phase = 0;
    else
        rt_phase = 0;
}

void configure_grip_wave(uint8_t side, uint8_t mode, uint8_t level)
{
    if (side > 1)
        return;
    grips[side] = mode;
    if (side == 0)
        left_phase = 0;
    else
        right_phase = 0;
}

static void sample_wave(bool active, uint8_t channel, uint8_t level, uint32_t *phase,
                        uint8_t *value)
{
    if (active) {
        if (!level)
            *phase = 0;
        else
            *value = (render_band(channel, level, 2000, phase) + 32768) >> 8;
    }
}

void render_rumble(uint8_t mask, uint8_t left, uint8_t right, uint8_t lt, uint8_t rt,
                   uint8_t *lt_out, uint8_t *rt_out, uint8_t *left_out, uint8_t *right_out)
{
    bool trigger = mask & 1;
    bool grip = (mask >> 1) & 1;
    uint8_t play_lt = 0, play_rt = 0, play_left = 0, play_right = 0;
    if (trigger) {
        play_lt = triggers[0] == TRIGGER_WAVE && lt >= thresholds[0];
        play_rt = triggers[1] == TRIGGER_WAVE && rt >= thresholds[1];
    }
    if (grip) {
        play_left = grips[0] == GRIP_WAVE;
        play_right = grips[1] == GRIP_WAVE;
    }

    /* Two samples per millisecond. Disabled channels keep their phase. */
    for (unsigned i = 0; i < 2; ++i) {
        uint8_t lt_sample = 128, rt_sample = 128, left_sample = 128, right_sample = 128;
        sample_wave(play_lt, 0, left, &lt_phase, &lt_sample);
        sample_wave(play_rt, 1, right, &rt_phase, &rt_sample);
        sample_wave(play_left, 2, left, &left_phase, &left_sample);
        sample_wave(play_right, 3, right, &right_phase, &right_sample);
        lt_out[i] = lt_sample;
        rt_out[i] = rt_sample;
        left_out[i] = left_sample;
        right_out[i] = right_sample;
    }
}
