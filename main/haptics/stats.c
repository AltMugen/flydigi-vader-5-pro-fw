#include "haptics/stats.h"
#include "haptics/channels.h"
#include "haptics/units.h"

uint8_t trigger_counts[2][5], grip_counts[2][3];
static uint8_t accepted, ignored, peak_lt, peak_rt, peak_left, peak_right;

static void increment(uint8_t *count)
{
    if (*count != UINT8_MAX)
        ++*count;
}

static uint8_t amplitude(const uint8_t *samples, uint8_t count)
{
    uint8_t peak = 0;
    if (!samples)
        return 0;
    for (uint8_t i = 0; i < count; ++i) {
        uint8_t sample = samples[i];
        uint8_t value = sample >= SAMPLE_CENTER ? sample - SAMPLE_CENTER : SAMPLE_CENTER - sample;
        if (value > peak)
            peak = value;
    }
    return peak;
}

static void update_peak(uint8_t *peak, const uint8_t *samples, uint8_t count)
{
    uint8_t value = amplitude(samples, count);
    if (value > *peak)
        *peak = value;
}

void record_haptics(uint8_t lt_mode, uint8_t rt_mode, uint8_t left_mode, uint8_t right_mode,
                    const uint8_t *lt, const uint8_t *rt, const uint8_t *left, const uint8_t *right,
                    uint8_t count)
{
    if (lt_mode < 5)
        increment(&trigger_counts[0][lt_mode]);
    if (rt_mode < 5)
        increment(&trigger_counts[1][rt_mode]);
    if (left_mode < 3)
        increment(&grip_counts[0][left_mode]);
    if (right_mode < 3)
        increment(&grip_counts[1][right_mode]);
    update_peak(&peak_lt, lt, count);
    update_peak(&peak_rt, rt, count);
    update_peak(&peak_left, left, count);
    update_peak(&peak_right, right, count);
}

void count_motor_packet(uint8_t valid)
{
    if (valid)
        increment(&accepted);
    else
        increment(&ignored);
}

uint8_t haptics_report(uint8_t *out)
{
    if (!out)
        return 0;
    for (uint8_t side = 0; side < 2; ++side)
        for (uint8_t i = 0; i < 5; ++i)
            out[side * 5 + i] = trigger_counts[side][i];
    for (uint8_t side = 0; side < 2; ++side)
        for (uint8_t i = 0; i < 3; ++i)
            out[10 + side * 3 + i] = grip_counts[side][i];
    out[16] = accepted;
    out[17] = ignored;
    out[18] = peak_lt;
    out[19] = peak_rt;
    out[20] = peak_left;
    out[21] = peak_right;
    uint8_t lt = trigger_mode(0) & 15, rt = trigger_mode(1) & 15;
    uint8_t left = grip_mode(0) & 15, right = grip_mode(1) & 15;
    out[22] = lt << 4 | rt;
    out[23] = left << 4 | right;
    return 24;
}
